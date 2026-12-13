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

#pragma once

#include "widget/widget.hpp"

#include "context.hpp"
#include "updateable.hpp"

namespace ruis {

class gui final
{
	friend class updateable;
	friend class widget;

public:
	const utki::shared_ref<ruis::context> context;

	ruis::context& ctx()
	{
		return this->context;
	}

	/**
	 * @brief Constructor.
	 * @param context - ruis context to use for this gui instance.
	 */
	gui(utki::shared_ref<ruis::context> context);

	gui(const gui&) = delete;
	gui& operator=(const gui&) = delete;

	gui(gui&&) = delete;
	gui& operator=(gui&&) = delete;

	~gui() = default;

private:
	utki::shared_ref<ruis::widget> root_widget;

public:
	/**
	 * @brief Set the root widget of the application.
	 * @param w - the widget to set as a root widget.
	 */
	void set_root(utki::shared_ref<ruis::widget> w);

	/**
	 * @brief Get current root widget.
	 * Root widget is always present, so it is safe to call this function at any time.
	 * By default, the root widget is set to a dummy ruis::widget object.
	 * @return reference to the currently set root widget.
	 */
	ruis::widget& get_root() noexcept
	{
		return this->root_widget.get();
	}

	/**
	 * @brief Get constant current root widget.
	 * Root widget is always present, so it is safe to call this function at any time.
	 * By default, the root widget is set to a dummy ruis::widget object.
	 * @return constant reference to the currently set root widget.
	 */
	const ruis::widget& get_root() const noexcept
	{
		return this->root_widget.get();
	}

	/**
	 * @brief Check whether the GUI tree has changed since the last rendering.
	 * Returns the dirty flag of the root widget; it is set whenever anything in the
	 * widget tree that affects the rendering output changes.
	 * @return true if the root widget is dirty.
	 */
	bool is_dirty() const noexcept
	{
		return this->get_root().is_dirty();
	}

	/**
	 * @brief Mark the whole GUI tree as changed since the last rendering.
	 * Calls set_dirty() on the root widget, which propagates the dirty flag
	 * to the whole widget tree, so the GUI will be rendered again on the next
	 * rendering pass.
	 */
	void set_dirty()
	{
		this->get_root().set_dirty();
	}

private:
	ruis::rect viewport_rect = {0, 0, 0, 0};

public:
	/**
	 * @brief Set viewport rectangle.
	 * Set the rectangular area within the native window where GUI will be rendered.
	 * @param rect - viewport rectangle within the native window, in pixels.
	 */
	void set_viewport(const ruis::rect& rect);

	/**
	 * @brief Render GUI.
	 * Uses the initial matrix of the rendering context.
	 * Clears the color buffer of the currently bound framebuffer before rendering;
	 * depth and stencil buffers are not cleared, individual widgets clear them if needed.
	 */
	void render() const;

	/**
	 * @brief Render GUI.
	 * Assumes that passed in matrix sets up a right-handed coordinate system so that:
	 * - x-axis right, left screen edge is at 0, right screen edge is at 1.
	 * - y-axis down, top screen edge is at 0, bottom screen edge is at 1.
	 * - z-axis away.
	 * Clears the color buffer of the currently bound framebuffer before rendering;
	 * depth and stencil buffers are not cleared, individual widgets clear them if needed.
	 * @param matrix - use this transformation matrix. Usually a renderer's initial matrix.
	 */
	void render(const mat4& matrix) const;

	/**
	 * @brief Feed in the mouse move event to GUI.
	 * @param pos - new position of the mouse pointer.
	 * @param id - ID of the mouse pointer.
	 */
	void send_mouse_move(
		const vec2& pos, //
		unsigned id
	);

	/**
	 * @brief Feed in the mouse button event to GUI.
	 * @param action - mouse button action, i.e. pressed or released.
	 * @param pos - position of the mouse pointer at the moment the button was pressed or released.
	 * @param button - mouse button.
	 * @param id - ID of the mouse pointer.
	 */
	void send_mouse_button(
		button_action action, //
		const vec2& pos,
		mouse_button button,
		unsigned id
	);

	/**
	 * @brief Feed in mouse hover event to GUI.
	 * Call this function when the mouse pointer enters or leaves the GUI viewport.
	 * @param is_hovered - whether the mouse pointer entered (true) the GUI area or left (false).
	 * @param id - mouse pointer ID.
	 */
	void send_mouse_hover(
		bool is_hovered, //
		unsigned id
	);

private:
	utki::flags<ruis::key_modifier> key_modifiers;

public:
	/**
	 * @brief Default key event handler.
	 * This handler is called with a key event that was not consumed, i.e. when there is no
	 * focused widget, or when the focused widget (and its ancestors up to the root widget)
	 * did not consume the key event. It can be used to catch "default" key events.
	 */
	std::function<void(key_event)> default_key_handler;

	/**
	 * @brief Feed in the key event to GUI.
	 * Note, this method is not supposed to receive repeated key events, when user holds down the key.
	 * @param action - button action, i.e. pressed or released.
	 * @param key_code - code of the key.
	 */
	void send_key(
		button_action action, //
		key key_code
	);

	/**
	 * @brief Input string provider.
	 * Override this class to pass in the character input information when user makes character input.
	 */
	struct input_string_provider {
		/**
		 * @brief Get string.
		 * Override this function to return entered text.
		 * @return The text that the user has entered.
		 */
		virtual std::u32string get() const = 0;

		input_string_provider() = default;

		input_string_provider(const input_string_provider&) = default;
		input_string_provider& operator=(const input_string_provider&) = default;

		input_string_provider(input_string_provider&&) = default;
		input_string_provider& operator=(input_string_provider&&) = default;

		virtual ~input_string_provider() = default;
	};

	/**
	 * @brief Feed in the character input event to the GUI.
	 * The idea with input_string_provider parameter is that we don't want to calculate the unicode string
	 * unless it is really needed, thus provide the string only when get() method is called.
	 * This method is supposed to receive also a repeated key events when user holds down the key, as well as initial
	 * key press. input_string_provider may provide empty string.
	 * @param string_provider - input string provider.
	 * @param key_code - key code associated with character input, can be unknown.
	 */
	void send_character_input(
		const input_string_provider& string_provider, //
		ruis::key key_code
	);

	/**
	 * @brief Probe the GUI: query its state and inject input events.
	 * This is the GUI-level counterpart of widget::probe(). It is not part of the
	 * widget probe fold: the gui owns the widget tree but is not a widget itself,
	 * so it handles its own set of commands and does not accumulate sections from
	 * any base class.
	 *
	 * Commands:
	 * - 'send_mouse_move { pos { x y } id { N } }': inject a mouse move event at
	 *   position (x, y) for mouse pointer N.
	 * - 'send_mouse_button { action { press | release } pos { x y } button { name } id { N } }':
	 *   inject a mouse button event.
	 * - 'send_key { action { press | release } key { name } }': inject a key event.
	 * - 'send_character_input { string { text } [ key { name } ] }': inject a
	 *   character input event; the associated key is optional (defaults to unknown).
	 * - 'set_minimized { true | false }': minimize or unminimize the window.
	 * - 'is_minimized': query whether the window is minimized; the response is
	 *   a single 'true' or 'false' node.
	 * - 'set_maximized { true | false }': maximize or unmaximize the window.
	 * - 'is_maximized': query whether the window is maximized; the response is
	 *   a single 'true' or 'false' node.
	 * - 'set_fullscreen { true | false }': enable or disable fullscreen mode.
	 * - 'is_fullscreen': query whether the window is fullscreen; the response is
	 *   a single 'true' or 'false' node.
	 * - 'get_dims': query the window dimensions in physical pixels; the response is
	 *   two nodes with the dimensions (x, y).
	 * - 'set_dims { x y }': set the window dimensions in physical pixels; the exact
	 *   requested dimensions are not guaranteed to be set.
	 * - 'set_mouse_cursor_visible { true | false }': make the mouse cursor visible
	 *   or hide it.
	 * - 'set_virtual_keyboard_visible { true | false }': show or hide the virtual
	 *   keyboard; the 'general' keyboard kind is used.
	 * - 'for_root { command }': forward command to the root widget's
	 *   probe(); the response is the root widget's probe response.
	 * - 'for_focused { command }': forward command to the focused widget's
	 *   probe(); if there is no focused widget, an error is returned.
	 *
	 * The 'send_mouse_*', 'send_key', 'send_character_input' and 'set_*' commands
	 * return either an 'ok' node (on success) or an 'error { diagnostic }' node
	 * (if a parameter is missing or malformed).
	 *
	 * @param command - probe command.
	 * @return probe response - a forest of response nodes. For the forwarded
	 *   commands the target widget's probe response (a set of named sections) is
	 *   flattened to the forest.
	 */
	tml::forest probe(const tml::tree& command);
};

} // namespace ruis
