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

#include "image_mouse_cursor.hpp"

#include "../../context.hpp"
#include "../../layout/pile_layout.hpp"
#include "../../util/util.hpp"

using namespace ruis;

image_mouse_cursor::image_mouse_cursor(
	const utki::shared_ref<ruis::context>& context, //
	all_parameters params,
	widget_list children
) :
	widget(
		context, //
		std::move(params.layout_params),
		std::move(params.widget)
	),
	// clang-format off
	container(
		context, //
		{
			.params = std::move(params.params)
		},
		std::move(children)
	),
	// clang-format on
	params(std::move(params.mouse_cursor_params))
{}

void image_mouse_cursor::set_cursor(const utki::shared_ref<const res::cursor>& cursor)
{
	this->params.cursor = cursor.to_shared_ptr();
	utki::assert(this->params.cursor);
	this->quad_tex.reset();

	// the rendered cursor image has changed
	this->set_dirty();
}

event_status image_mouse_cursor::on_mouse_move(const mouse_move_event& e)
{
	// the cursor is rendered at this->cursor_pos, so any pointer move may change the
	// rendered output; the position itself is tracked only for the main pointer
	if (e.pointer_id == 0) {
		this->cursor_pos = e.pos;
	}
	this->set_dirty();
	return this->container::on_mouse_move(e);
}

event_status image_mouse_cursor::on_mouse_button(const mouse_button_event& e)
{
	// any button event may change the rendered output, mark dirty to be safe
	this->set_dirty();
	return this->container::on_mouse_button(e);
}

void image_mouse_cursor::render(const ruis::mat4& matrix) const
{
	this->container::render(matrix);

	if (!this->params.cursor) {
		return;
	}

	if (!this->is_hovered(0)) {
		return;
	}

	if (!this->quad_tex) {
		utki::assert(this->params.cursor);
		this->quad_tex = this->params.cursor->image().get(this->context.get().units).to_shared_ptr();
	}

	utki::assert(this->quad_tex);

	mat4 matr(matrix);
	matr.translate(this->cursor_pos);
	matr.translate(-this->params.cursor->hotspot());
	matr.scale(this->quad_tex->dims().to<real>());

	this->context.get().ren().render(
		matr, //
		*this->quad_tex
	);
}

utki::shared_ref<ruis::image_mouse_cursor> ruis::make::image_mouse_cursor(
	const utki::shared_ref<ruis::context>& context, //
	ruis::image_mouse_cursor::all_parameters params,
	ruis::widget_list children
)
{
	if (!params.params.layout) {
		params.params.layout = ruis::layout::pile;
	}

	return utki::make_shared<ruis::image_mouse_cursor>(
		context, //
		std::move(params),
		std::move(children)
	);
}
