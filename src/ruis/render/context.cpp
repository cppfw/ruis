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

#include "context.hpp"

using namespace ruis::render;

std::vector<ruis::render::context*> ruis::render::context::cur_context_stack;

context::context(
	utki::shared_ref<ruis::render::native_window> native_window, //
	utki::shared_ref<const ruis::render::factory> factory, //
	parameters params
) :
	native_window(std::move(native_window)),
	factory(std::move(factory)),
	initial_matrix(std::move(params.initial_matrix))
{
	// insert this context to the bottom of the current contexts stack
	cur_context_stack.insert(cur_context_stack.begin(), this);

	if (this->is_current()) {
		// this context is the first one created, so it should become current
		this->native_window.get().bind_rendering_context();
	}
}

context::~context()
{
	if (this->is_current()) {
		cur_context_stack.pop_back();
	}

	// remove all occurrencies of this context from current contexts stack,
	// because there can be several of them
	{
		auto subrange_to_remove = std::ranges::remove(cur_context_stack, this);
		cur_context_stack.erase(
			subrange_to_remove.begin(), //
			subrange_to_remove.end()
		);
	}

	if (!cur_context_stack.empty()) {
		cur_context_stack.back()->native_window.get().bind_rendering_context();
	} else {
		// no render contexts are left, so make the factory's shared rendering
		// context current: the shared render objects created by the factory
		// must be destroyed with a valid current context
		this->factory.get().bind();
	}
}

void context::apply(std::function<void()> func)
{
	utki::assert(func != nullptr, SL);

	if (this->is_current()) {
		// this context is already current
		func();
		return;
	}

	cur_context_stack.push_back(this);

	utki::scope_exit restore_old_current_context_scope_exit([&]() {
		utki::assert(this->is_current(), SL);
		cur_context_stack.pop_back();
		if (!cur_context_stack.empty()) {
			// bind the previous context
			cur_context_stack.back()->native_window.get().bind_rendering_context();
		}
	});

	this->native_window.get().bind_rendering_context();

	utki::assert(this->is_current(), SL);

	func();
}

void context::set_framebuffer(frame_buffer* fb)
{
	// TODO: check that the framebuffer belongs to this context
	this->set_framebuffer_internal(fb);
	if (fb) {
		this->cur_fb = fb->weak_from_this();
	} else {
		this->cur_fb.reset();
	}
}

void context::set_simple_alpha_blending()
{
	this->enable_blend(true);
	this->set_blend_func(
		context::blend_factor::src_alpha,
		context::blend_factor::one_minus_src_alpha,
		context::blend_factor::one,
		context::blend_factor::one_minus_src_alpha
	);
}

void context::set_vsync_enabled(bool enabled)
{
	this->apply([&]() {
		this->native_window.get().set_vsync_enabled(enabled);
	});
}