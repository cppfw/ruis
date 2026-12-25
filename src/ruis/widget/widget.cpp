/*
ruis - GUI framework

Copyright (C) 2012-2026  Ivan Gagis <igagis@gmail.com>

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

/* ================ LICENSE END ================ */

#include "widget.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <vector>

#include <fsif/vector_file.hpp>
#include <rasterimage/image_variant.hpp>
#include <utki/base64.hpp>
#include <utki/debug.hpp>

#include "../context.hpp"
#include "../util/to_tml.hpp"
#include "../util/util.hpp"

#include "container.hpp"

using namespace std::string_literals;

using namespace ruis;

widget::widget(
	const utki::shared_ref<ruis::context>& context, //
	layout_parameters layout_params,
	parameters params
) :
	context(context),
	layout_params(std::move(layout_params)),
	params(std::move(params))
{}

std::shared_ptr<widget> widget::try_get_widget(std::string_view id, bool allow_itself) noexcept
{
	if (allow_itself && this->id() == id) {
		return utki::make_shared_from(*this).to_shared_ptr();
	}
	return nullptr;
}

widget& widget::get_root_widget()
{
	if (!this->parent()) {
		return *this;
	}
	return this->parent()->get_root_widget();
}

widget* widget::try_get_ancestor(const std::string& id)
{
	if (!this->parent()) {
		return nullptr;
	}

	if (this->parent()->id() == id) {
		return this->parent();
	}

	return this->parent()->try_get_ancestor(id);
}

widget& widget::get_ancestor(const std::string& id)
{
	auto* a = this->try_get_ancestor(id);
	if (!a) {
		std::stringstream ss;
		ss << "ancestor with id = '" << id << "' not found";
		throw std::logic_error(ss.str());
	}
	return *a;
}

bool widget::has_ancestor(const widget& w) const noexcept
{
	if (!this->parent()) {
		return false;
	}

	if (static_cast<const widget*>(this->parent()) == &w) {
		return true;
	}

	return this->parent()->has_ancestor(w);
}

void widget::move_to(const vec2& new_pos)
{
	this->params.rectangle.p = new_pos;

	// the widget is rendered at a different place now, the rendered output is stale
	this->set_dirty();
}

void widget::resize(const ruis::vec2& new_dims)
{
	if (this->params.rectangle.d == new_dims) {
		if (this->is_layout_dirty()) {
			this->lay_out();
		}
		return;
	}

	using std::max;

	this->params.rectangle.d = max(new_dims, real(0)); // clamp bottom
	this->on_resize();
}

void widget::on_resize()
{
	this->lay_out();
}

void widget::lay_out()
{
	this->set_dirty();
	this->layout_dirty = false;
	this->on_lay_out();
}

utki::shared_ref<widget> widget::remove_from_parent()
{
	if (!this->parent()) {
		throw std::logic_error("widget::remove_from_parent(): widget is not added to the parent");
	}
	auto ret = utki::make_shared_from(*this);
	this->parent()->erase(this->parent()->find(*this));
	return ret;
}

utki::shared_ref<widget> widget::replace_by(const utki::shared_ref<widget>& w)
{
	if (!this->parent()) {
		throw std::logic_error("this widget is not added to any parent");
	}

	// TODO: performace can be improved by adding dedicated container::replace_by(iter, widget) function
	this->parent()->insert(w, this->parent()->find(*this));

	w.get().layout_params = std::move(this->layout_params);

	return this->remove_from_parent();
}

void widget::invalidate_layout() noexcept
{
	// layout change implies the rendered output is stale as well
	this->set_dirty();

	if (this->layout_dirty) {
		return;
	}
	this->layout_dirty = true;
	if (this->parent()) {
		this->parent()->invalidate_layout();
	}
}

void widget::invalidate_subtree_layout() noexcept
{
	// Mark only this widget as layout-dirty. This method does not invalidate the layout of
	// this widget's ancestors (unlike invalidate_layout()); containers override it to also
	// mark their children. The dirty flag is also set on this widget (and propagated to its
	// ancestors), while the descendants' dirty flags are set as part of the (re-)layout pass
	// via widget::lay_out().
	this->set_dirty();
	this->layout_dirty = true;
}

void widget::render_internal(const ruis::mat4& matrix) const
{
	if (!this->rect().d.is_positive()) {
		// note: the dirty flag is intentionally not cleared here, so that the widget is
		// (re-)rendered as soon as it gets a positive size again
		return;
	}

	auto& r = this->context.get().renderer.get();

	if (this->is_cache_enabled()) {
		if (this->dirty) {
			utki::scope_exit scissor_test_enabled_scope_exit(
				[&r, scissor_test_was_enabled = r.ctx().is_scissor_enabled()]() {
					r.ctx().enable_scissor(scissor_test_was_enabled);
				}
			);
			r.ctx().enable_scissor(false);

			// the existing cache framebuffer is passed in for re-use (render_to_texture()
			// allocates a new one only if the dimensions do not match)
			this->cache_frame_buffer = this->render_to_texture(this->cache_frame_buffer).to_shared_ptr();
		}

		// after rendering to texture it is most likely there will be transparent areas, so enable simple blending
		r.ctx().set_simple_alpha_blending();

		this->render_from_cache(matrix);
	} else {
		if (this->is_depth_enabled()) {
			r.ctx().enable_depth(true);
			r.ctx().clear_framebuffer_depth();
		}

		if (this->is_clip_enabled()) {
			r4::rectangle<uint32_t> scissor = this->compute_viewport_rect(matrix);

			r4::rectangle<uint32_t> old_scissor{};
			bool scissor_test_was_enabled = r.ctx().is_scissor_enabled();
			if (scissor_test_was_enabled) {
				old_scissor = r.ctx().get_scissor();
				scissor.intersect(old_scissor);
			} else {
				r.ctx().enable_scissor(true);
			}

			r.ctx().set_scissor(scissor);

			this->render(matrix);

			if (scissor_test_was_enabled) {
				r.ctx().set_scissor(old_scissor);
			} else {
				r.ctx().enable_scissor(false);
			}
		} else {
			this->render(matrix);
		}

		r.ctx().enable_depth(false);
	}

	// the widget has been re-rendered, its rendered output is up to date now
	this->dirty = false;

	// render border
#ifdef M_RUIS_RENDER_WIDGET_BORDERS
	ruis::ColorPosShader& s = App::inst().shaders.colorPosShader;
	s.Bind();
	ruis::mat4 matr(matrix);
	matr.scale(this->rect().d);
	s.set_matrix(matr);

	if (this->is_hovered()) {
		s.SetColor(r4::vector3<float>(0, 1, 0));
	} else {
		s.SetColor(r4::vector3<float>(1, 0, 1));
	}
	s.render(s.quad01Fan, Shader::EMode::LINE_LOOP);
#endif
}

utki::shared_ref<render::frame_buffer> widget::render_to_texture(std::shared_ptr<render::frame_buffer> reuse) const
{
	auto& r = this->context.get().renderer.get();

	auto fb = [&]() {
		auto dims = this->rect().d.to<uint32_t>();

		if (reuse && reuse->dims() == dims) {
			utki::assert(reuse, SL);
			return utki::shared_ref(std::move(reuse));
		}

		return r.ctx().make_framebuffer(
			r.ctx().fac().make_texture_2d( //
				rasterimage::format::rgba,
				dims,
				{}
			),
			this->is_depth_enabled() ? r.ctx().fac().make_texture_depth(dims)
									 : std::shared_ptr<ruis::render::texture_depth>(nullptr),
			nullptr
		);
	}();

	fb.get().apply([&]() {
		r.ctx().clear_framebuffer_color();

		utki::scope_exit depth_scope_exit([old_depth = r.ctx().is_depth_enabled(), &r]() {
			r.ctx().enable_depth(old_depth);
		});
		r.ctx().enable_depth(this->is_depth_enabled());

		if (this->is_depth_enabled()) {
			r.ctx().clear_framebuffer_depth();
		}

		this->render(make_viewport_matrix(r.ctx().initial_matrix, this->rect().d));
	});

	return fb;
}

void widget::render_from_cache(const mat4& matrix) const
{
	ruis::mat4 matr(matrix);
	matr.scale(this->rect().d);

	auto& r = this->context.get().renderer.get();
	utki::assert(this->cache_frame_buffer);
	utki::assert(this->cache_frame_buffer->color);
	r.shaders().pos_tex->render(
		matr, //
		r.obj().pos_tex_quad_01_vao.get(),
		*this->cache_frame_buffer->color
	);
}

void widget::set_dirty() noexcept
{
	if (this->dirty) {
		return;
	}
	this->dirty = true;
	if (this->parent()) {
		this->parent()->set_dirty();
	}
}

bool widget::on_key_internal(const ruis::key_event& e)
{
	if (this->is_interactive()) {
		if (this->on_key(e) == event_status::consumed) {
			return true;
		}
	}

	if (this->parent()) {
		return this->parent()->on_key_internal(e);
	}

	return false;
}

void widget::focus() noexcept
{
	//	ASSERT(App::inst().thisIsUIThread())

	if (this->is_focused()) {
		return;
	}

	this->context.get().set_focused_widget(utki::make_shared_from(*this).to_shared_ptr());
}

void widget::unfocus() noexcept
{
	//	ASSERT(App::inst().thisIsUIThread())

	if (!this->is_focused()) {
		return;
	}

	utki::assert(
		[&]() {
			return this->context.get().focused_widget.lock() && this->context.get().focused_widget.lock().get() == this;
		},
		SL
	);

	this->context.get().set_focused_widget(nullptr);
}

void widget::unfocus_if_focused_is_self_or_descendant()
{
	auto focused = this->context.get().focused_widget.lock();

	for (const widget* w = focused.get(); w != nullptr; w = w->parent()) {
		if (w == this) {
			this->context.get().set_focused_widget(nullptr);
			return;
		}
	}
}

r4::rectangle<uint32_t> widget::compute_viewport_rect(const mat4& matrix) const noexcept
{
	return {
		{
         .p1 = this->ctx().ren().ctx().to_window_coords(matrix * vec2(0, 0)),
         .p2 = this->ctx().ren().ctx().to_window_coords(matrix * this->rect().d) //
		}
	};
}

ruis::vec2 widget::get_absolute_pos() const noexcept
{
	if (!this->parent()) {
		return this->rect().p;
	}
	return this->parent()->get_absolute_pos() + this->rect().p;
}

ruis::rect widget::get_absolute_rect() const noexcept
{
	if (this->parent()) {
		return {this->get_absolute_pos(), this->rect().d};
	}
	return this->rect();
}

vec2 widget::measure(
	const ruis::vec2& quotum, //
	const r4::vector2<measure_mode>& mode
) const
{
	vec2 ret;
	// TODO: use utki::zip
	for (unsigned i = 0; i != ret.size(); ++i) {
		// The natural size of a plain widget is 0.
		if (mode[i] == measure_mode::exactly) {
			ret[i] = quotum[i];
		} else {
			ret[i] = 0;
		}
	}
	return ret;
}

vec2 widget::get_pos_in_ancestor(vec2 pos, const widget* ancestor)
{
	if (ancestor == this || !this->parent()) {
		return pos;
	}

	utki::assert(
		[this]() -> bool {
			return this->parent();
		},
		SL
	);

	return this->parent()->get_pos_in_ancestor(this->rect().p + pos, ancestor);
}

layout_parameters& widget::get_layout_params()
{
	if (this->parent()) {
		this->parent()->invalidate_layout();
	}

	// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
	return const_cast<layout_parameters&>(this->get_layout_params_const());
}

widget& widget::get_widget(std::string_view id, bool allow_itself)
{
	auto w = this->try_get_widget(id, allow_itself);
	if (!w) {
		std::stringstream ss;
		ss << "widget '" << id << "' not found in '" << this->id() << "'";

		// gui scripts are supposed to be static (not dynamically generated),
		// so if there is no expected widget the gui script, then it is a logic error
		throw std::logic_error(ss.str());
	}
	return *w;
}

void widget::set_enabled(bool enable)
{
	//	TRACE(<< "widget::set_enabled(): enable = " << enable << " this->name() = " << this->name()<< std::endl)
	if (this->params.enabled.has_value() && this->params.enabled == enable) {
		return;
	}

	this->params.enabled = enable;

	// un-hover this widget if it becomes disabled because it is not supposed to receive mouse input
	if (!this->is_enabled()) {
		this->set_unhovered();
	}

	this->on_enabled_change();
}

void widget::set_visible(bool visible)
{
	this->params.visible = visible;
	if (!this->is_visible()) {
		this->set_unhovered();
	}

	// visibility change affects the rendered output
	this->set_dirty();
}

void widget::set_unhovered()
{
	auto hover_set = std::move(this->hovered);
	this->hovered = {};
	utki::assert(this->hovered.size() == 0, SL);
	for (auto h : hover_set) {
		this->on_hovered_change(h);
	}
}

void widget::set_hovered(bool is_hovered, unsigned pointer_id)
{
	if (is_hovered == this->is_hovered(pointer_id)) {
		return;
	}
	//	TRACE(<< "widget::setHovered(): isHovered = " << isHovered << " this->name() = " << this->name() << std::endl)

	if (is_hovered) {
		utki::assert(
			[&]() {
				return !this->is_hovered(pointer_id);
			},
			SL
		);
		this->hovered.insert(pointer_id);
	} else {
		utki::assert(
			[&]() {
				return this->is_hovered(pointer_id);
			},
			SL
		);
		this->hovered.erase(pointer_id);
	}

	// NOTE: hover state is intentionally not marked dirty here. In this codebase hover does
	// not change the rendered output of widgets (no style/render layer keys off hover), so
	// invalidating on every hover change would over-invalidate. Widgets that do render
	// differently based on hover are expected to mark themselves dirty from their own
	// on_hovered_change() override.
	this->on_hovered_change(pointer_id);
}

void widget::reload()
{
	this->invalidate_layout();
	this->on_reload();
}

vec2 widget::measure_within_parent(
	const vec2& parent_dims, //
	const r4::vector2<measure_mode>& parent_mode
) const
{
	const layout_parameters& lp = this->get_layout_params_const();
	vec2 d;
	r4::vector2<measure_mode> mode;
	for (unsigned i = 0; i != 2; ++i) {
		const auto& dim = lp.dims[i];

		switch (dim.get_type()) {
			case ruis::dim::type::max:
				if (parent_mode[i] == measure_mode::exactly) {
					// we know the child will be resized to the parent size for max when layouting,
					// so we measure it with exactly the parent size
					d[i] = parent_dims[i];
					mode[i] = measure_mode::exactly;
					break;
				}
				// otherwise 'max' behaves the same as 'min'
				[[fallthrough]];
			case ruis::dim::type::undefined:
				[[fallthrough]];
			case ruis::dim::type::min:
				// measured against the space actually available, so the widget reports its size
				// clamped to it (the result is additionally clamped to parent_dims below);
				// to get the unclamped natural size, pass measure_infinite_quotum as the
				// parent dimension in that direction
				d[i] = parent_dims[i];
				mode[i] = measure_mode::at_most;
				break;
			case ruis::dim::type::fill:
				if (parent_mode[i] == measure_mode::exactly) {
					d[i] = parent_dims[i];
				} else {
					d[i] = 0;
				}
				mode[i] = measure_mode::exactly;
				break;
			case ruis::dim::type::length:
				d[i] = dim.get_length().get(this->context);
				mode[i] = measure_mode::exactly;
				break;
		}
	}
	if (mode.x() == measure_mode::at_most || mode.y() == measure_mode::at_most) {
		vec2 md = this->measure(d, mode);
		for (unsigned i = 0; i != md.size(); ++i) {
			if (mode[i] == measure_mode::at_most) {
				d[i] = md[i];
			}
		}
	}
	// 'min', 'undefined' and 'max' dimensions are clamped to the space actually available,
	// i.e. the widget is not made bigger than parent_dims ('fill' and 'length' are exact sizes)
	using std::min;
	for (unsigned i = 0; i != 2; ++i) {
		const auto t = lp.dims[i].get_type();
		if (dim::is_min_type(t) || t == ruis::dim::type::max) {
			d[i] = min(d[i], parent_dims[i]);
		}
	}
	return d;
}

namespace {

// Compute the index path that locates the widget starting from the root
// widget. The first element is the index of the topmost ancestor (the one
// that is a direct child of the root) within the root, and the last element
// is the index of the widget itself within its parent. This order matches
// the 'index' addressing node of the 'for' command run on the root widget.
std::vector<std::size_t> get_index_path(const widget& w)
{
	std::vector<std::size_t> path;
	for (const widget* cur = &w; cur->parent() != nullptr; cur = cur->parent()) {
		const container* p = cur->parent();
		utki::assert(p, SL);
		const auto it = p->find(*cur);
		path.push_back(size_t(std::distance(p->begin(), it)));
	}
	std::ranges::reverse(path);
	return path;
}

} // namespace

widget::probe_response_set widget::probe(const tml::tree& command)
{
	// The response is a single section named after this widget's demangled type. Each command
	// branch below fills in its children, and the section is returned once, after the if/else
	// chain. A single-valued command places its value as a direct child (no wrapper named after
	// the command, mirroring how get_state reports 'rect' without a 'state' wrapper). Unknown
	// commands yield an empty response.
	tml::tree response(tml::leaf(utki::demangle(typeid(widget))));

	if (command.value == "get_state") {
		// clang-format off
		response.children = {
			tml::tree("id"s, {tml::leaf(this->id())}),
			to_tml(this->get_layout_params_const()),
			tml::tree("rect"s, to_tml(this->rect())),
			tml::tree("layout_dirty"s, {to_tml(this->is_layout_dirty())}),
			tml::tree("clip"s, {to_tml(this->is_clip_enabled())}),
			tml::tree("visible"s, {to_tml(this->is_visible())}),
			tml::tree("enabled"s, {to_tml(this->is_enabled())}),
			tml::tree("depth"s, {to_tml(this->is_depth_enabled())}),
			tml::tree("focused"s, {to_tml(this->is_focused())}),
			tml::tree("cache"s, {
				tml::tree("enabled"s, {to_tml(this->is_cache_enabled())}),
				tml::tree("dirty"s, {to_tml(this->dirty)}),
				tml::tree("present"s, {to_tml(this->cache_frame_buffer != nullptr)}),
			}),
		};
		// clang-format on
	} else if (command.value == "get_abs_rect") {
		// the rectangle's component nodes (p, d) go in directly as children, no 'abs_rect' wrapper
		response.children = to_tml(this->get_absolute_rect());
	} else if (command.value == "get_index") {
		// the index-path components go in directly as children, no 'index' wrapper
		const auto path = get_index_path(*this);
		for (const std::size_t i : path) {
			response.children.emplace_back(to_tml(i));
		}
	} else if (command.value == "get_render") {
		// Render the widget into a fresh framebuffer, read the color attachment back, encode it
		// as a PNG in memory and base64-encode the bytes so the image can be transported in the
		// probe response. Rendering and the pixel readback require the rendering context to be
		// current, and a probe command is not guaranteed to run inside a current context (the app
		// drives probe_server::exec() from its main loop, outside the per-frame render), so the
		// work is wrapped in rendering_context::apply(), which makes the context current and
		// restores the previous one afterwards.
		rasterimage::image_variant imvar;
		this->ctx().ren().ctx().apply([&]() {
			imvar = this->render_to_texture().get().get_color_pixels();
		});

		fsif::vector_file png_file;
		imvar.write_png(png_file);
		const auto png_bytes = png_file.reset_data();
		const auto b64 = utki::base64_encode(png_bytes);

		// the base64 PNG goes in directly as the single child, no 'render' wrapper
		response.children.emplace_back(tml::leaf(b64));
	} else if (command.value == "get_tree") {
		// the section is named after this widget's dynamic (final) type rather
		// than the static 'widget' base, so the tree reports each node's concrete
		// class; the id node is included only when the widget has a non-empty id,
		// and the rect node is always included (same shape as the 'rect' node of
		// the 'get_state' command)
		response.value = tml::leaf(utki::demangle(typeid(*this)));
		if (!this->id().empty()) {
			response.children.emplace_back(tml::tree("id"s, {tml::leaf(this->id())}));
		}
		response.children.emplace_back("rect"s, to_tml(this->rect()));
	} else if (command.value == "run") {
		// 'run' command: run each child command on this widget one after another and
		// wrap each command's probe response in a node named after the command. The
		// overall response is the single (static-class) section whose children are the
		// per-command wrapped responses, in the order of the child commands.
		for (const auto& sub_command : command.children) {
			probe_response_set resp = this->probe(sub_command);
			response.children.emplace_back(
				tml::leaf(sub_command.value.string), //
				flatten(std::move(resp))
			);
		}
	} else {
		// Unknown commands result in an empty response.
		return {};
	}

	return {std::move(response)};
}
