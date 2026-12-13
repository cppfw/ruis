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

#include "tiling_area.hpp"

#include <optional>

#include "../label/gap.hpp"

using namespace ruis;

namespace {
const ruis::real minimal_tile_size_pp = 30;
const auto dragger_size_pp = 5;
} // namespace

namespace ruis::internal {
class dragger : public ruis::gap
{
	// id of the pointer that grabbed the gap, nullopt = not grabbed
	std::optional<unsigned> grabbed_by_pointer_id;
	ruis::vec2 grab_point;

	tiling_area& owner;

	ruis::render::native_window::cursor_id arrows_cursor_id = 0; // 0 = no cursor pushed

public:
	// TODO: use shared_ref?
	std::shared_ptr<ruis::widget> prev_widget;
	std::shared_ptr<ruis::widget> next_widget;

	dragger(
		const utki::shared_ref<ruis::context>& c, //
		tiling_area& owner,
		styled<ruis::color> color
	) :
		ruis::widget(c, {}, {}),
		// clang-format off
		ruis::gap(context,
			{
				.color = std::move(color)
			}
		),
		// clang-format on
		owner(owner)
	{}

	event_status on_mouse_button(const ruis::mouse_button_event& e) override
	{
		if (e.button != ruis::mouse_button::left) {
			return event_status::propagate;
		}

		if (e.action == button_action::press) {
			// only the first pointer can start grabbing the gap
			if (!this->grabbed_by_pointer_id.has_value()) {
				this->grabbed_by_pointer_id = e.pointer_id;
				this->grab_point = e.pos;

				// the grab state affects rendering, so the rendering output is stale
				this->set_dirty();
			}
		} else {
			if (this->grabbed_by_pointer_id.has_value() && this->grabbed_by_pointer_id.value() == e.pointer_id) {
				this->grabbed_by_pointer_id.reset();

				// the grab state affects rendering, so the rendering output is stale
				this->set_dirty();

				if (!this->is_hovered(e.pointer_id)) {
					this->context.get().window().pop_mouse_cursor(this->arrows_cursor_id);
				}
			}
		}

		return event_status::consumed;
	}

	event_status on_mouse_move(const ruis::mouse_move_event& e) override
	{
		if (!this->grabbed_by_pointer_id.has_value() || this->grabbed_by_pointer_id.value() != e.pointer_id) {
			return event_status::propagate;
		}

		auto [long_index, trans_index] = this->owner.get_long_trans_indices();

		auto delta = (e.pos - this->grab_point)[long_index];

		// delta[trans_index] = ruis::real(0);

		utki::assert(this->prev_widget, SL);
		utki::assert(this->next_widget, SL);

		auto old_prev_dim = this->prev_widget->rect().d[long_index];
		auto old_next_dim = this->next_widget->rect().d[long_index];

		auto new_prev_dim = old_prev_dim + delta;
		auto new_next_dim = old_next_dim - delta;

		using std::max;
		using std::min;

		// clamp new tile dimensions to minimum tile size
		new_prev_dim = max(new_prev_dim, this->owner.min_tile_size);
		new_next_dim = max(new_next_dim, this->owner.min_tile_size);

		if (delta >= 0) {
			delta = min(delta, old_next_dim - new_next_dim);
		} else {
			delta = max(delta, new_prev_dim - old_prev_dim);
		}

		vec2 delta_vec;
		delta_vec[long_index] = delta;
		delta_vec[trans_index] = 0;

		this->move_by(delta_vec);

		this->prev_widget->resize_by(delta_vec);

		this->next_widget->resize_by(-delta_vec);
		this->next_widget->move_by(delta_vec);

		this->owner.notify_tiles_resized();

		return event_status::consumed;
	}

	void on_hovered_change(unsigned pointer_id) override
	{
		// this widget renders differently when hovered, so mark itself as dirty
		this->set_dirty();

		// the cursor is not changed while a grab is in progress
		if (this->grabbed_by_pointer_id.has_value()) {
			return;
		}

		if (this->is_hovered(pointer_id)) {
			this->arrows_cursor_id = this->context.get().window().push_mouse_cursor( //
				[&]() {
					if (this->owner.is_vertical()) {
						return ruis::mouse_cursor::up_down_arrow;
					} else {
						return ruis::mouse_cursor::left_right_arrow;
					}
				}()
			);
		} else {
			this->context.get().window().pop_mouse_cursor(this->arrows_cursor_id);
		}
	}

	void render(const ruis::mat4& matrix) const override
	{
		if (this->is_hovered() || this->grabbed_by_pointer_id.has_value()) {
			this->ruis::gap::render(matrix);
		}
	}
};
} // namespace ruis::internal

tiling_area::tiling_area(
	const utki::shared_ref<ruis::context>& context, //
	all_parameters params,
	ruis::widget_list children
) :
	tiling_area(
		context, //
		params,
		ruis::make::container(
			context,
			{},
			std::move(children) //
		)
	)
{}

tiling_area::tiling_area(
	const utki::shared_ref<ruis::context>& context, //
	all_parameters& params,
	utki::shared_ref<ruis::container> content_container
) :
	ruis::widget(
		context,
		std::move(params.layout_params),
		std::move(params.widget) //
	),
	ruis::oriented({.vertical = false}),
	// clang-format off
	ruis::container(context,
		{},
		{
			content_container
		}
	),
	// clang-format on
	containing_widget(
		context, //
		content_container.get()
	),
	min_tile_size(context.get().units.pp_to_px(minimal_tile_size_pp)),
	params([&]() {
		constexpr uint32_t default_dragger_color = 0xffff8080;

		if (params.tiling_area_params.dragger_color.get().is_undefined()) {
			params.tiling_area_params.dragger_color = default_dragger_color;
		}
		return std::move(params.tiling_area_params);
	}())
{
	this->get_container().move_to({0, 0});
}

void tiling_area::on_lay_out()
{
	auto [long_index, trans_index] = this->get_long_trans_indices();

	using std::max;

	// calculate current length of all tiles
	ruis::real tiles_length = 0;

	for (const auto& t : this->get_container()) {
		tiles_length += max( //
			t.get().rect().d[long_index],
			this->min_tile_size
		);
	}

	const auto& content_dims = this->rect().d;

	using std::round;

	// arrange tiles
	if (content_dims[long_index] >= tiles_length) {
		ruis::vec2 pos{0, 0};
		for (auto& t : this->get_container()) {
			ruis::real tile_length = max( //
				t.get().rect().d[long_index],
				this->min_tile_size
			);

			utki::assert(tiles_length > 0, SL);

			ruis::vec2 dims;
			dims[trans_index] = content_dims[trans_index];
			dims[long_index] = content_dims[long_index] * (tile_length / tiles_length);
			dims = round(dims);
			t.get().resize(dims);
			t.get().move_to(pos);
			pos[long_index] += dims[long_index];
		}
	} else {
		ruis::real left_length = content_dims[long_index];

		ruis::vec2 pos{0, 0};

		for (auto& t : this->get_container()) {
			ruis::real tile_length = max(t.get().rect().d[long_index], this->min_tile_size);

			utki::assert(tiles_length > 0, SL);

			ruis::vec2 dims;
			dims[trans_index] = content_dims[trans_index];
			dims[long_index] = left_length * (tile_length / tiles_length);
			if (dims[long_index] <= this->min_tile_size) {
				dims[long_index] = this->min_tile_size;
			}
			tiles_length -= tile_length;
			left_length -= dims[long_index];
			dims = round(dims);

			t.get().resize(dims);
			t.get().move_to(pos);
			pos[long_index] += dims[long_index];
		}
	}

	this->get_container().resize(content_dims);

	// ====================
	// = lay out draggers =

	utki::assert(this->size() >= 1);

	auto num_draggers = [&]() -> size_t {
		if (this->get_container().empty()) {
			return 0;
		} else {
			return this->get_container().size() - 1;
		}
	}();

	// remove redundant draggers
	while (this->size() - 1 > num_draggers) {
		this->pop_back();
	}

	// add missing draggers
	while (this->size() - 1 < num_draggers) {
		this->push_back(utki::make_shared<internal::dragger>(
			this->context, //
			*this,
			this->params.dragger_color
		));
	}

	ruis::vec2 dragger_dims;
	dragger_dims[long_index] = this->context.get().units.pp_to_px(dragger_size_pp);
	dragger_dims[trans_index] = this->rect().d[trans_index];

	for (auto i = std::next(this->begin()); i != this->end(); ++i) {
		auto index = size_t(std::distance(this->begin(), i)) - 1;

		utki::assert(
			[this, index]() -> bool {
				return index < this->get_container().size();
			},
			SL
		);

		auto& dragger = dynamic_cast<internal::dragger&>(i->get());

		dragger.prev_widget = this->get_container().children()[index].to_shared_ptr();
		dragger.next_widget = this->get_container().children()[index + 1].to_shared_ptr();

		dragger.resize(dragger_dims);

		ruis::vec2 dragger_pos;
		dragger_pos[trans_index] = ruis::real(0);
		dragger_pos[long_index] = round(dragger.next_widget->rect().p[long_index] - dragger_dims[long_index] / 2);
		dragger.move_to(dragger_pos);
	}

	this->notify_tiles_resized();
}

ruis::vec2 tiling_area::measure(
	const ruis::vec2& quotum, //
	const r4::vector2<measure_mode>& mode
) const
{
	auto [long_index, trans_index] = this->get_long_trans_indices();

	ruis::vec2 ret;

	// longitudinal index
	if (mode[long_index] == measure_mode::at_most) {
		ret[long_index] = this->min_tile_size * real(this->get_container().size());
	} else {
		ret[long_index] = quotum[long_index];
	}

	// transverse index
	if (mode[trans_index] == measure_mode::at_most) {
		vec2 tile_quotum;
		r4::vector2<measure_mode> tile_mode;
		tile_quotum[long_index] = this->min_tile_size;
		tile_mode[long_index] = measure_mode::exactly;
		tile_quotum[trans_index] = measure_infinite_quotum;
		tile_mode[trans_index] = measure_mode::at_most;

		real d = 0;
		for (const auto& w : this->get_container()) {
			auto measured = w.get().measure(tile_quotum, tile_mode);
			using std::max;
			d = max(d, measured[trans_index]);
		}
		ret[trans_index] = d;
	} else {
		ret[trans_index] = quotum[trans_index];
	}

	return ret;
}

void tiling_area::notify_tiles_resized()
{
	if (this->tiles_resized_handler) {
		this->tiles_resized_handler(*this);
	}
}

utki::shared_ref<ruis::tiling_area> make::tiling_area(
	const utki::shared_ref<ruis::context>& context, //
	ruis::tiling_area::all_parameters params,
	ruis::widget_list children
)
{
	if (params.tiling_area_params.dragger_color.get().is_undefined()) {
		params.tiling_area_params.dragger_color = context.get().style().get_color_highlight();
	}

	return utki::make_shared<ruis::tiling_area>(
		context, //
		std::move(params),
		std::move(children)
	);
}
