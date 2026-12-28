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

#include <memory>
#include <optional>
#include <set>
#include <string>

#include <r4/matrix.hpp>
#include <r4/rectangle.hpp>
#include <r4/vector.hpp>
#include <tml/tree.hpp>
#include <utki/shared.hpp>
#include <utki/types.hpp>

#include "../config.hpp"
#include "../layout/layout_parameters.hpp"
#include "../layout/measure_mode.hpp"
#include "../render/texture_2d.hpp"
#include "../util/events.hpp"
#include "../util/key.hpp"
#include "../util/units.hpp"

namespace ruis {

class context;
class container;
class layout;

/**
 * @brief Status of event handling by widgets.
 */
enum class event_status {
	/**
	 * @brief The event was consumed.
	 * The event should not propagate to parent widgets.
	 */
	consumed,

	/**
	 * @brief The event was not sonsumed.
	 * The event should propagate to parent widgets.
	 */
	propagate
};

/**
 * @brief Base widget class.
 */
class widget : virtual public utki::shared
{
	friend class container;
	friend class context;
	friend class gui;
	friend class layout;

public:
	const utki::shared_ref<ruis::context> context;

	/**
	 * @brief Shorthand alias for this->context.
	 * @return Reference to the context of this widget.
	 */
	ruis::context& ctx() noexcept
	{
		return this->context;
	}

	/**
	 * @brief Shorthand alias for this->context.
	 * @return Constant reference to the context of this widget.
	 */
	const ruis::context& ctx() const noexcept
	{
		return this->context;
	}

private:
	// NOLINTNEXTLINE(clang-analyzer-webkit.NoUncountedMemberChecker, "false-positive")
	container* parent_container = nullptr;

	std::set<unsigned> hovered;

public:
	/**
	 * @brief Check if scissor test is enabled for this widget.
	 * @return true if scissor test is enabled.
	 * @return false otherwise.
	 */
	bool is_clip_enabled() const noexcept
	{
		return this->params.clip.value_or(false);
	}

	/**
	 * @brief Enable/Disable scissor test.
	 * @param enable - whether to enable (true) or disable (false) the scissor test.
	 */
	void set_clip(bool enable) noexcept
	{
		this->params.clip = enable;
	}

private:
	/**
	 * @brief Dirty flag: set when the widget's rendered output is stale and the widget needs
	 * re-rendering. Set via set_dirty(), propagated up to the ancestors up to the root widget,
	 * and consumed (cleared) by render_internal() after the widget has been re-rendered.
	 * For widgets with caching enabled it also drives the re-rasterization of the cache texture;
	 * the cache framebuffer itself is retained across dirty marks and re-used on re-rasterization.
	 */
	mutable bool dirty = true;
	mutable std::shared_ptr<render::frame_buffer> cache_frame_buffer;

	void render_from_cache(const mat4& matrix) const;

public:
	/**
	 * @brief Mark this widget's rendered output as dirty (stale, needs re-rendering).
	 * Sets the dirty flag on this widget and propagates it up to all ancestors up to the root
	 * widget (stopping early at an ancestor which is already dirty). The GUI render loop uses
	 * the root widget's dirty flag to decide whether the GUI needs to be re-rendered.
	 * If this widget uses render caching, its cache texture is not released but re-used for the
	 * next re-rasterization, which is performed on the next rendering of this widget.
	 * Call this method whenever the widget's visual contents change.
	 */
	void set_dirty() noexcept;

	/**
	 * @brief Check if this widget's rendered output is dirty (stale, needs re-rendering).
	 * @return true if the widget needs re-rendering.
	 * @return false otherwise.
	 */
	bool is_dirty() const noexcept
	{
		return this->dirty;
	}

public:
	/**
	 * @brief Enable/disable caching.
	 * If caching is enabled for this widget then it will first be rendered to a texture.
	 * And then the texture will be rendered to the frame buffer each time the widget needs to be drawn.
	 * Next time the texture will be re-rendered only when cache is cleared.
	 * @param enabled - whether to enable or disable the caching.
	 */
	void set_cache(bool enabled) noexcept
	{
		this->params.cache = enabled;
	}

	/**
	 * @brief Render this widget to texture.
	 * @param reuse - try to re-use the existing texture to avoid new texture allocation.
	 *                If dimensions of the passed in texture are different from dimensions
	 *                of the widget then new texture will be allocated.
	 * @return Texture containing rendered widget.
	 */
	utki::shared_ref<render::frame_buffer> render_to_texture( //
		std::shared_ptr<render::frame_buffer> reuse = nullptr
	) const;

private:
	bool layout_dirty = true;

public:
	std::string_view id() const
	{
		return this->params.id;
	}

	/**
	 * @brief Get layout parameters of the widget.
	 * This method invalidates layout.
	 * @return Layout parameters of the widget.
	 */
	layout_parameters& get_layout_params();

	/**
	 * @brief Get constant layout parameters of the widget.
	 * @return Constant layout parameters of the widget.
	 */
	const layout_parameters& get_layout_params_const() const
	{
		return this->layout_params;
	}

	/**
	 * @brief Request re-layout.
	 * Set a flag on the widget indicating to the framework that the widget needs a re-layout.
	 * The laying out will be performed before drawing.
	 * If the widget is added to some parent, the flag will be set on all ancestors down to the root as well.
	 */
	void invalidate_layout() noexcept;

	/**
	 * @brief Request re-layout of this widget and all of its descendants.
	 * Marks this widget and every widget in its subtree as layout-dirty, so that the next
	 * layout pass re-lays-out the entire subtree.
	 * Use this when a parameter that this widget or one of its descendants depends on has
	 * changed but is not part of the widget tree (e.g. the live window insets, which are
	 * referenced by a padding's borders).
	 * invalidate_layout() alone is not sufficient here, because it only marks this widget
	 * and its ancestors, whereas the layout algorithms skip clean children when laying out
	 * a parent, so the change would not reach the descendants.
	 *
	 * Note: unlike invalidate_layout(), this method does NOT invalidate the layout of this
	 * widget's ancestors; it only affects this widget and its descendants.
	 *
	 * The default implementation marks only this widget as layout-dirty.
	 * Containers override this method to also mark their children.
	 */
	virtual void invalidate_subtree_layout() noexcept;

	/**
	 * @brief Called when layouting of the widget is needed.
	 * Override this method to arrange widget's contents if needed.
	 */
	virtual void on_lay_out() {}

	/**
	 * @brief Perform layouting of the widget's contents.
	 */
	void lay_out();

	/**
	 * @brief Check if this widget's contents need to be layed out.
	 * @return true if this widget needs re-layouting.
	 * @return false otherwise.
	 */
	bool is_layout_dirty() const noexcept
	{
		return this->layout_dirty;
	}

	/**
	 * @brief Get widget's parent container.
	 * @return Widget's parent container.
	 */
	const container* parent() const noexcept
	{
		return this->parent_container;
	}

	/**
	 * @brief Get widget's parent container.
	 * @return Widget's parent container.
	 */
	container* parent() noexcept
	{
		return this->parent_container;
	}

	/**
	 * @brief Remove widget from parent container.
	 * Be careful when calling this method from within another method of the widget
	 * as it may result in immediate destruction of the widget if there are no
	 * references to this widget left.
	 * @return pointer to this widget.
	 */
	utki::shared_ref<widget> remove_from_parent();

	/**
	 * @brief Replace this widget by another widget.
	 * Replaces this widget in its parent by the given widget.
	 * Be careful when calling this method from within another method of the widget
	 * as it may result in immediate destruction of the widget if there are no
	 * references to this widget left.
	 * @param w - widget to replace this one by.
	 * @return Shared reference to this widget.
	 */
	utki::shared_ref<widget> replace_by(const utki::shared_ref<widget>& w);

	/**
	 * @brief Check if the widget is hovered by at least one pointer.
	 * @return true if hovered by at least one pointer.
	 * @return false otherwise.
	 */
	bool is_hovered() const noexcept
	{
		return this->hovered.size() != 0;
	}

	/**
	 * @brief Check if widget is hovered by given pointer.
	 * @param pointer_id - pointer id to check against.
	 * @return true if widget is hovered by given pointer id.
	 * @return false otherwise.
	 */
	bool is_hovered(unsigned pointer_id) const noexcept
	{
		return this->hovered.find(pointer_id) != this->hovered.end();
	}

private:
	void set_hovered(bool is_hovered, unsigned pointer_id);

	void set_unhovered();

public:
	/**
	 * @brief Get widget's rectangle.
	 * The rectangle is in parent's coordinates.
	 * @return Widget's rectangle.
	 */
	const ruis::rect& rect() const noexcept
	{
		return this->params.rectangle;
	}

	/**
	 * @brief Get widget's position in absolute coordinates.
	 * @return widget's position in absolute coordinates.
	 */
	ruis::vec2 get_absolute_pos() const noexcept;

	/**
	 * @brief Get widget's rectangle in absolute coordinates.
	 * @return widget's absolute coordinates rectangle.
	 */
	ruis::rect get_absolute_rect() const noexcept;

	/**
	 * @brief Get rectangle occupied by the widget in viewport coordinates.
	 * @param matrix - transformation matrix which transforms point (0,0) to left top corner point of the widget.
	 * @return Rectangle of the widget in viewport coordinates.
	 */
	r4::rectangle<uint32_t> compute_viewport_rect(const mat4& matrix) const noexcept;

	/**
	 * @brief Move widget to position within its parent.
	 * @param new_pos - new widget's position.
	 */
	void move_to(const vec2& new_pos);

	/**
	 * @brief Shift widget within its parent.
	 * @param delta - vector to shift the widget by.
	 */
	void move_by(const vec2& delta)
	{
		this->move_to(this->params.rectangle.p + delta);
	}

	/**
	 * @brief Set new dimensions of the widget.
	 * @param new_dims - new dimensions of the widget.
	 */
	void resize(const vec2& new_dims);

	/**
	 * @brief Extend or shrink the widget dimensions by given value.
	 * @param delta - value to change the widget dimensions by.
	 */
	void resize_by(const vec2& delta)
	{
		this->resize(this->rect().d + delta);
	}

	/**
	 * @brief Try get widget by id.
	 * Get widget by ID from the widget hierarchy. Since simple widget cannot have children,
	 * this implementation just checks if id of this widget is the looked up id and if so it returns
	 * pointer to this widget or nullptr otherwise.
	 * @param id - id of the widget to search for.
	 * @param allow_itself - whether it is allowed to return itself in case id matches.
	 * @return pointer to the widget if found.
	 * @return nullptr if there is no widget with given id found.
	 */
	virtual std::shared_ptr<widget> try_get_widget(
		std::string_view id, //
		bool allow_itself = true
	) noexcept;

	/**
	 * @brief Try get widget by id.
	 * Same as try_get_widget() but also tries to cast the widget object to a specified class.
	 * @param id - id of the widget to search for.
	 * @param allow_itself - whether it is allowed to return itself in case id matches.
	 * @return pointer to the widget if found.
	 * @return nullptr if there is no widget with given id found or if the widget could not be cast to specified class.
	 */
	template <typename widget_type>
	std::shared_ptr<widget_type> try_get_widget_as(
		std::string_view id, //
		bool allow_itself = true
	) noexcept
	{
		return std::dynamic_pointer_cast<widget_type>(this->try_get_widget(
			id, //
			allow_itself
		));
	}

	/**
	 * @brief Try get widget by class.
	 * This function first checks if this widget can be dynamic_cast'ed to the requested class,
	 * and if it can then it returns pointer to this widget. Then it checks if this widget is a container
	 * and searches for requested widget class among the container's child widgets.
	 * @param allow_itself - whether it is allowed to return itself in case type matches.
	 * @return pointer to the first found widget which can be cast to the requested class.
	 */
	template <typename widget_type>
	std::shared_ptr<widget_type> try_get_widget(bool allow_itself = true) noexcept;

	/**
	 * @brief Get widget.
	 * @param id - id of the widget to get.
	 * @param allow_itself - whether it is allowed to return itself in case id matches.
	 * @return reference to the widget.
	 * @throw std::logic_error - if no widget with given id has been found.
	 */
	widget& get_widget(
		std::string_view id, //
		bool allow_itself = true
	);

	const widget& get_widget(
		std::string_view id, //
		bool allow_itself = true
	) const
	{
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
		return const_cast<utki::remove_const_pointer<decltype(this)>::type*>(this)->get_widget(
			id, //
			allow_itself
		);
	}

	/**
	 * @brief Get widget of specific type by its id.
	 * @param id - id of the widget to get.
	 * @param allow_itself - whether it is allowed to return itself in case id and type matches.
	 * @return reference to the requested widget.
	 * @throw std::logic_error - if no widget with given id has been found.
	 * @throw std::bad_cast - if requested widget is not of the specified type.
	 */
	template <typename widget_type>
	widget_type& get_widget_as(
		std::string_view id, //
		bool allow_itself = true
	)
	{
		return dynamic_cast<widget_type&>(this->get_widget(
			id, //
			allow_itself
		));
	}

	/**
	 * @brief Get widget of a specific type.
	 * @param allow_itself - whether it is allowed to return itself in case type matches.
	 * @return reference to the requested widget.
	 */
	template <typename widget_type>
	widget_type& get_widget(bool allow_itself = true);

	/**
	 * @brief Recursively find all widgets of given type.
	 * @param allow_itself - whether it is allowed to return itself in case type matches.
	 * @return list of widgets found.
	 */
	template <class widget_type>
	std::vector<utki::shared_ref<widget_type>> get_all_widgets(bool allow_itself = true);

	/**
	 * @brief Get root widget.
	 * @return reference to the root widget.
	 */
	widget& get_root_widget();

	/**
	 * @brief Get const root widget.
	 * @return const reference to the root widget.
	 */
	const widget& get_root_widget() const
	{
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
		return const_cast<utki::remove_const_pointer<decltype(this)>::type*>(this)->get_root_widget();
	}

public:
	struct parameters {
		/**
		 * @brief Widget id.
		 */
		std::string id;

		/**
		 * @brief Initial widget rectangle within its parent.
		 * Default position is (0, 0) and default size is (-1, -1).
		 * Negative size values assure that if the widget is governed by a layout
		 * it will be resized (and will recieve on_resize() notification) before it's first render.
		 */
		ruis::rect rectangle = {0, -1};

		/**
		 * @brief Clip widgets contents by widget's border.
		 * Defaults to false if undefined.
		 */
		std::optional<bool> clip;

		/**
		 * @brief Enable caching widget's image to texture.
		 * Defaults to false if undefined.
		 */
		std::optional<bool> cache;

		/**
		 * @brief Visibility of the widget.
		 * Defaults to true if undefined.
		 */
		std::optional<bool> visible;

		/**
		 * @brief Widget's enabled state.
		 * Defaults to true if undefined.
		 */
		std::optional<bool> enabled;

		/**
		 * @brief Usage of depth buffer for rendering the widget.
		 * Defaults to false if undefined.
		 */
		std::optional<bool> depth;
	};

	struct all_parameters {
		ruis::layout_parameters layout_params;
		ruis::widget::parameters widget;
	};

private:
	layout_parameters layout_params;
	parameters params;

public:
	/**
	 * @brief Get currently set parameters.
	 * @return Constant reference to the widget's parameters.
	 */
	const parameters& get_params() const noexcept
	{
		return this->params;
	}

protected:
	widget(
		const utki::shared_ref<ruis::context>& context, //
		layout_parameters layout_params,
		parameters params
	);

public:
	widget(const widget&) = delete;
	widget& operator=(const widget&) = delete;

	widget(widget&&) = delete;
	widget& operator=(widget&&) = delete;

public:
	~widget() override = default;

	/**
	 * @brief Render widget to screen.
	 * Override this method to render sub-classed widgets. This
	 * implementation does nothing.
	 * @param matrix - transformation matrix to use when rendering.
	 */
	virtual void render(const ruis::mat4& matrix) const {}

private:
	void render_internal(const ruis::mat4& matrix) const;

private:
	bool on_key_internal(const ruis::key_event& e);

private:
	bool focused = false;

public:
	/**
	 * @brief Handle keyboard key event.
	 * This method is called by framework when a widget is requested to handle a key event.
	 * So, the widget is either a focused widget or root widget.
	 * @param e - key event information structure.
	 * @return Event handling status. Default implementation returns 'propagate'.
	 */
	virtual event_status on_key(const ruis::key_event& e)
	{
		return event_status::propagate;
	}

	/**
	 * @brief Set this widget as focused.
	 * Focused widget will receive keyboard events.
	 */
	void focus() noexcept;

	/**
	 * @brief Unfocus this widget.
	 */
	void unfocus() noexcept;

	/**
	 * @brief Drops the focus if the focused widget is this widget or one of its descendants.
	 *
	 * This is needed to avoid keeping a focused widget that is no longer attached to the widget tree:
	 * a focused widget is expected to be a part of the widget tree, otherwise, e.g., its periodic
	 * updates (like the cursor blinking of a text input) would access the already destroyed parent widgets.
	 */
	void unfocus_if_focused_is_self_or_descendant();

	/**
	 * @brief Check if this widget is focused.
	 * @return true if widget is focused.
	 * @return false otherwise.
	 */
	bool is_focused() const noexcept
	{
		return this->focused;
	}

	/**
	 * @brief Called when keyboard input focus changes.
	 */
	virtual void on_focus_change() {}

	/**
	 * @brief Handle mouse button event.
	 * This function is called by framework when widget receives mouse button event.
	 * @param event - mouse button event information, like button, pointer position, etc.
	 * @return Event handling status. Default implementation returns 'propagate'.
	 */
	virtual event_status on_mouse_button(const mouse_button_event& event)
	{
		return event_status::propagate;
	}

	/**
	 * @brief Handle mouse move event.
	 * Called by framework when mouse pointer was moved within the widget.
	 * @param event - mouse move event information, like new pointer position, pointer id.
	 * @return Event handling status. Default implementation returns 'propagate'.
	 */
	virtual event_status on_mouse_move(const mouse_move_event& event)
	{
		return event_status::propagate;
	}

	/**
	 * @brief Handle mouse hover changed event.
	 * Called by framework when mouse pointer enters or leaves the widget boundaries.
	 * @param pointer_id - id of the mouse pointer on systems with multiple mouse pointers, like multitouch screens.
	 */
	virtual void on_hovered_change(unsigned pointer_id)
	{
		//		TRACE(<< "widget::on_hover_change(): this->IsHovered() = " << this->IsHovered() << std::endl)
	}

	/**
	 * @brief Invoked when widget's size changes.
	 * Default implementation performs laying out of the widget by calling its lay_out() method.
	 */
	virtual void on_resize();

	/**
	 * @brief Called when parent of this widget changes.
	 * Called when parent of the widget changes. This happens when widget is
	 * added to or removed from a container.
	 */
	virtual void on_parent_change() {}

	/**
	 * @brief Measure how big a widget wants to be.
	 * Given the space quotum determine what dimensions widget wants to have to properly draw.
	 * @param quotum - space available to widget. In at_most mode the quotum is the upper limit of the
	 * size the widget is allowed to take, in exactly mode the quotum is the exact size the widget
	 * will be resized to.
	 * @param mode - measurement mode for each dimension. In at_most mode the widget is expected to
	 * report the minimum size needed to display the widget without its content being truncated in that
	 * direction (clamped to the quotum), in exactly mode the widget is expected to return the given
	 * quotum as is.
	 * @return Measured desired widget dimensions.
	 */
	virtual vec2 measure(
		const vec2& quotum, //
		const r4::vector2<measure_mode>& mode
	) const;

	/**
	 * @brief Measure the widget's dimensions as if it were placed within a parent.
	 * Resolves the widget's layout parameters against the given parent dimensions and
	 * parent measure mode, i.e. resolves the 'min', 'max', 'fill' and 'length' dimension
	 * types against the parent and reports the resulting dimensions.
	 * @param parent_dims - dimensions of the parent widget.
	 * @param parent_mode - the parent's measure mode for each dimension, determines how 'max'
	 *        and 'fill' dimensions resolve against the parent (exactly for a concrete parent
	 *        size, at_most for a minimum-size query).
	 * @return The resolved dimensions of the widget.
	 *
	 * A 'min' (or 'undefined') dimension is always clamped to the parent_dims, i.e. the widget is
	 * measured as at_most against the space actually available to it and is not made bigger than
	 * that space. A 'max' dimension is stretched to the parent_dims if the parent mode is exactly,
	 * otherwise it is clamped to the parent_dims as well. If the widget must not be clamped in some
	 * direction (e.g. scrollable content), pass measure_infinite_quotum as the parent dimension in
	 * that direction.
	 */
	vec2 measure_within_parent(
		const vec2& parent_dims, //
		const r4::vector2<measure_mode>& parent_mode
	) const;

public:
	/**
	 * @brief Show/hide widget.
	 * @param visible - whether to show (true) or hide (false) the widget.
	 */
	void set_visible(bool visible);

	/**
	 * @brief Check if widget is visible.
	 * @return true if the widget is visible.
	 * @return false otherwise.
	 */
	bool is_visible() const noexcept
	{
		return this->params.visible.value_or(true);
	}

	/**
	 * @brief Enable/disable the widget.
	 * @param enable - whether to enable (true) or disable (false) the widget.
	 */
	void set_enabled(bool enable);

	/**
	 * @brief Check if the widget is currently enabled.
	 * @return true if the widget is currently enabled.
	 * @return false otherwise.
	 */
	bool is_enabled() const noexcept
	{
		return this->params.enabled.value_or(true);
	}

	/**
	 * @brief Invoked when enabled state of the widget changes.
	 */
	virtual void on_enabled_change() {}

	/**
	 * @brief Check if widget can receive user input.
	 * Checks if widget is enabled and visible, so it can receive user input.
	 * @return true if widget can receive user input.
	 * @return false otherwise.
	 */
	bool is_interactive() const noexcept
	{
		return this->is_enabled() && this->is_visible();
	}

	/**
	 * @brief Check if the widget uses depth buffer.
	 * @return true if the widget uses depth buffer for rendering.
	 * @return false otherwise.
	 */
	bool is_depth_enabled() const noexcept
	{
		return this->params.depth.value_or(false);
	}

	/**
	 * @brief Check if the widget caches its rendered image.
	 * @return true if the widget uses render caching.
	 * @return false otherwise.
	 */
	bool is_cache_enabled() const noexcept
	{
		return this->params.cache.value_or(false);
	}

	/**
	 * @brief Check if point is within the widget bounds.
	 * @param pos - point to check in widget coordinates.
	 * @return true if point is inside of the widget boundaries.
	 * @return false otherwise.
	 */
	bool overlaps(const ruis::vec2& pos) const noexcept
	{
		return ruis::rect(ruis::vec2(0, 0), this->rect().d).overlaps(pos);
	}

	/**
	 * @brief Find ancestor with given id and of given class.
	 * @param id - id to look for. If empty, then any ancestor of the given class will match.
	 * @return pointer to the found ancestor widget.
	 * @return nullptr if no ancestor which satisfies the conditions was found.
	 */
	template <typename widget_type>
	widget_type* try_get_ancestor(const std::string& id = std::string()); // defined in container.hpp

	/**
	 * @brief Get ancestor widget with given id.
	 * @param id - id to look for.
	 * @return pointer to the found ancestor widget.
	 * @return nullptr in case no ancestor widget with given id was found.
	 */
	widget* try_get_ancestor(const std::string& id);

	const widget* try_get_ancestor(const std::string& id) const
	{
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
		return const_cast<utki::remove_const_pointer<decltype(this)>::type*>(this)->try_get_ancestor(id);
	}

	/**
	 * @brief Get ancestor with given id and of given class.
	 * @param id - id to look for. If empty, then any ancestor of the given class will match.
	 * @return pointer to the found ancestor widget.
	 * @return nullptr if no ancestor which satisfies the conditions was found.
	 */
	template <typename widget_type>
	widget_type& get_ancestor(const std::string& id = std::string()); // defined in container.hpp

	/**
	 * @brief Get ancestor widget with given id.
	 * @param id - id to look for.
	 * @return reference to the found ancestor widget.
	 * @throw std::logic_error - in case no ancestor widget with given id was found.
	 */
	widget& get_ancestor(const std::string& id);

	const widget& get_ancestor(const std::string& id) const
	{
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
		return const_cast<utki::remove_const_pointer<decltype(this)>::type*>(this)->get_ancestor(id);
	}

	/**
	 * @brief Check if given widget is an ancestor of this widget.
	 * @param w - ancestor widget to check.
	 * @return true if given widget is an ancestor of this widget.
	 * @return false otherwise.
	 */
	bool has_ancestor(const widget& w) const noexcept;

	/**
	 * @brief Calculate position in ancestor coordinates.
	 * @param pos - position to translate to ancestor coordinates.
	 * @param ancestor - ancestor of the widget hierarchy relatively to which the translation is to be done.
	 *        If null then it will go down till the root widget.
	 * @return translated position.
	 */
	vec2 get_pos_in_ancestor(vec2 pos, const widget* ancestor = nullptr);

public:
	/**
	 * @brief Reload widget's resources.
	 * Requests widget to reload it's resources due to poissible change
	 * in mounted resource packs of the resource_loader, or change in context::units values.
	 * This function will invalidate the layout and call virtual on_reload().
	 */
	void reload();

	/**
	 * @brief Called when the widget is requested to reload it's resources.
	 * This function is called when widget is requesterd to reload it's resources.
	 * This can be useful when, for example, there was a change to mounted resource
	 * packs of the resource_loader, or change of context::units values.
	 * The widget is expected to reload it's resources loaded via resource_loader.
	 */
	virtual void on_reload() {}

	template <typename resource_type>
	void reload(std::shared_ptr<resource_type>& p);

	template <typename resource_type>
	void reload(utki::shared_ref<resource_type>& p);

public:
	/**
	 * @brief Comparison of probe response sections.
	 * The response sections are compared by name (tree value) only, the content is ignored.
	 * This is a strict weak ordering in which sections with the same name
	 * are considered equivalent.
	 * This comparator is needed to store probe response sections in a std::set,
	 * so that sections with the same name are considered equal and only one copy is kept in the set.
	 */
	struct probe_section_less {
		bool operator()(const tml::tree& a, const tml::tree& b) const
		{
			return a.value.string < b.value.string;
		}
	};

	/**
	 * @brief Type of a probe response.
	 * A probe response is a set of sections. A section is a tml tree whose
	 * value (name) is the name of the class (in the final class inheritance hierarchy)
	 * which has handled the command.
	 * For fold commands (e.g. 'get_state') the response contains one section
	 * per class in the inheritance chain; for non-fold commands it contains
	 * a single section (e.g. the 'get_children' command is handled by the
	 * container class and results in a single 'ruis::container' section).
	 * The set is ordered by probe_section_less comparator, so sections are identified
	 * by name: sections with the same name are considered equal and the set
	 * keeps a single copy. This is what handles (virtual) multiple
	 * inheritance, where a shared base can contribute the same section more
	 * than once (once per inheritance path).
	 */
	using probe_response_set = std::set<tml::tree, probe_section_less>;

	/**
	 * @brief Handle a probe (debug inspection) command.
	 * The probe mechanism is used to inspect the widget tree for debugging
	 * and testing purposes. The command is expressed as a tml tree
	 * and the response as a set of sections (see widget::probe_response_set).
	 *
	 * Command format: a tml tree whose value is the command name and whose
	 * children are the command parameters, if any.
	 *
	 * Response format: a set of sections. A section is a tml tree whose
	 * value (name) is the name of the class in the final class's inheritance
	 * hierarchy which has handled the command.
	 * Sections are identified by name; sections with the same name are
	 * considered equal and the set keeps a single copy.
	 *
	 * Fold convention: some commands are "folds". For a fold command a derived
	 * class implements the override by calling the base implementation first
	 * and adding its own section to the result, so the response accumulates
	 * one section per class in the inheritance chain. In case of (virtual)
	 * multiple inheritance, a shared base can contribute the same section more
	 * than once (once per inheritance path); the set semantics keeps a single
	 * copy. For a non-fold command the response contains a single section.
	 *
	 * Unknown commands are ignored and result in an empty response.
	 *
	 * Commands handled by the widget class:
	 * - 'get_state' (fold): no parameters. Adds a single section named after
	 *   the widget's class which reports the widget state: id, layout
	 *   parameters, rectangle, layout dirty flag, clip, visibility, enabled,
	 *   depth, focus and cache state.
	 * - 'get_abs_rect' (non-fold): no parameters. Adds a single section named
	 *   after the widget's class which reports the widget's absolute rectangle
	 *   (get_absolute_rect()) as its component nodes (p, d), with no enclosing
	 *   'abs_rect' node.
	 * - 'get_index' (non-fold): no parameters. Adds a single section named
	 *   after the widget's class which reports the widget's index path from
	 *   the root widget as one leaf per level, with no enclosing 'index' node:
	 *   the first value is the index of the topmost ancestor within the root
	 *   and the last is the index of the widget within its parent (the root
	 *   widget itself yields an empty section). The leaves are the indices, in
	 *   order, that the 'index' addressing node of the 'for' command expects.
	 * - 'get_render' (non-fold): no parameters. Renders the widget into a fresh
	 *   framebuffer, reads the color attachment back, encodes it as a PNG and
	 *   reports the base64-encoded PNG data directly as the section's single
	 *   child, with no enclosing 'render' node.
	 * - 'get_tree' (non-fold): no parameters. Adds a single section named after
	 *   the widget's final (dynamic) class (not the static 'widget' base),
	 *   reporting the widget's id in an 'id' node (included only when the id is
	 *   non-empty) and its rect in a 'rect' node. For a container,
	 *   container::probe() additionally adds a 'children' node carrying the
	 *   recursive get_tree section of each child, so the command reports the
	 *   whole widget subtree rooted at the widget.
	 * - 'run' (non-fold): run a batch of probe commands on this widget. The 'run'
	 *   node's children are the commands to run, in order. Each command is run on
	 *   this widget (via the virtual probe() dispatch, so fold commands produce
	 *   their full multi-section response) and its probe response is wrapped in a
	 *   node named after the command, which becomes a child of the single section
	 *   named after this widget's class. The wrapped command nodes appear in the
	 *   same order as the child commands. A command which yields an empty response
	 *   (e.g. an unknown command) produces an empty node.
	 *
	 * @param command - probe command.
	 * @return probe response.
	 */
	virtual probe_response_set probe(const tml::tree& command);
};

} // namespace ruis

// include definitions for forward declared classes
#include "../context.hpp"

#include "container.hpp"

template <typename resource_type>
void ruis::widget::reload(std::shared_ptr<resource_type>& p)
{
	if (!p) {
		return;
	}
	p = this->context.get().loader().load<resource_type>(p->get_id());
}

template <typename resource_type>
void ruis::widget::reload(utki::shared_ref<resource_type>& p)
{
	p = this->context.get().loader().load<resource_type>(p->get_id());
}
