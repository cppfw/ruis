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

#include <map>
#include <vector>

#include <utki/shared_ref.hpp>

#include "../config.hpp"
#include "../layout/trivial_layout.hpp"
#include "../util/util.hpp"
#include "../util/widget_list.hpp"

#include "widget.hpp"

namespace ruis {

/**
 * @brief Container widget.
 * A widget which can contain children widgets.
 */
class container : virtual public widget
{
private:
	// NOTE: according to C++11 standard it is undefined behaviour to read the inactive union member,
	//       but we rely on compiler implementing it the right way.
	//       See https://en.cppreference.com/w/cpp/language/union for details about reading inactive members of a union.
	union children_union {
		widget_list variable;

		// this member never becomes active one, but we will read it when we need
		// semiconstant list of children
		semiconst_widget_list semiconstant;

		// this member never becomes active one, but we will read it when we need
		// constant list of children
		const_widget_list constant;

		children_union(widget_list wl) :
			// this sets the 'variable' member of the union as an active one
			variable(std::move(wl))
		{}

		children_union(const children_union&) = delete;
		children_union& operator=(const children_union&) = delete;

		children_union(children_union&&) = delete;
		children_union& operator=(children_union&&) = delete;

		~children_union()
		{
			this->variable.~widget_list();
		}
	} children_list;

private:
	struct mouse_capture_info {
		std::weak_ptr<widget> capturing_widget;
		unsigned num_buttons_captured;
	};

	// map which maps pointer ID to a pair holding reference to capturing widget and number of mouse capture clicks
	std::map<
		unsigned, //
		mouse_capture_info //
		>
		mouse_capture_map;

private:
	// flag indicating that modifications to children list are blocked
	bool is_blocked = false;

	class blocked_flag_guard
	{
		bool& blocked;

	public:
		blocked_flag_guard(bool& blocked) :
			blocked(blocked)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-prefer-member-initializer)
			this->blocked = true;
		}

		blocked_flag_guard(const blocked_flag_guard&) = delete;
		blocked_flag_guard& operator=(const blocked_flag_guard&) = delete;

		blocked_flag_guard(blocked_flag_guard&&) = delete;
		blocked_flag_guard& operator=(blocked_flag_guard&&) = delete;

		~blocked_flag_guard() noexcept
		{
			this->blocked = false;
		}
	};

protected:
	void render_child(
		const mat4& matrix, //
		const widget& c
	) const;

public:
	struct parameters {
		std::shared_ptr<ruis::layout> layout;
	};

	struct all_parameters {
		ruis::layout_parameters layout_params;
		ruis::widget::parameters widget;
		parameters params;
	};

private:
	utki::shared_ref<ruis::layout> layout;

public:
	container(
		const utki::shared_ref<ruis::context>& context, //
		all_parameters params,
		widget_list children
	);

	container(const container&) = delete;
	container& operator=(const container&) = delete;

	container(container&&) = delete;
	container& operator=(container&&) = delete;

	~container() override = default;

	const ruis::layout& get_layout() const
	{
		return this->layout.get();
	}

	void render(const mat4& matrix) const override;

	event_status on_mouse_button(const mouse_button_event& event) override;

	event_status on_mouse_move(const mouse_move_event& event) override;

	void on_hovered_change(unsigned pointer_id) override;

	ruis::vec2 measure(
		const ruis::vec2& quotum, //
		const r4::vector2<measure_mode>& mode
	) const override;

	/**
	 * @brief Layout child widgets.
	 * This implementation of layout method checks if any of child widgets needs re-layout and if so it calls layout
	 * method on them.
	 */
	void on_lay_out() override;

	/**
	 * @brief Mark this container and all of its children (recursively) as layout-dirty.
	 */
	void invalidate_subtree_layout() noexcept override;

	/**
	 * @brief Change Z order of a child widget.
	 * This function invalidates iterators which were obtained before calling to it.
	 * @param child - child widget to change Z order of.
	 * @param before - iterator into the children list before which to insert the child.
	 * @return new child iterator.
	 */
	widget_list::const_iterator change_child_z_position(
		widget_list::const_iterator child, //
		widget_list::const_iterator before
	);

private:
	// same as insert() but does not call on_children_change()
	widget_list::const_iterator insert_internal(
		utki::shared_ref<widget> w, //
		widget_list::const_iterator before
	);

	void set_widget_parent(widget& w);

public:
	/**
	 * @brief Insert a widget to the container.
	 * This function invalidates iterators which were obtained before calling to it.
	 * @param w - widget to insert.
	 * @param before - iterator within this container before which the widget will be inserted.
	 * @return iterator pointing to the newly inserted widget.
	 */
	widget_list::const_iterator insert(
		utki::shared_ref<widget> w, //
		widget_list::const_iterator before
	);

	/**
	 * @brief Insert a widget to the end of children list of the container.
	 * This function invalidates iterators which were obtained before calling to it.
	 * @param w - widget to insert.
	 * @return iterator pointing to the newly inserted widget.
	 */
	widget_list::const_iterator push_back(utki::shared_ref<widget> w);

private:
	// same as push_back(span) but does not call on_children_change()
	void push_back_internal(utki::span<const utki::shared_ref<widget>> ww);

public:
	/**
	 * @brief Insert widgets to the end of children list of the container.
	 * This function invalidates iterators which were obtained before calling to it.
	 * @param ww - span of widgets to insert.
	 */
	void push_back(utki::span<const utki::shared_ref<widget>> ww);

	/**
	 * @brief Remove last child.
	 */
	void pop_back();

	/**
	 * @brief Remove child from container.
	 * This function invalidates iterators which were obtained before calling to it.
	 * @param child - iterator of the child to remove.
	 * @return iterator pointing to the next child after removed one.
	 */
	widget_list::const_iterator erase(widget_list::const_iterator child);

	/**
	 * @brief Remove child from container.
	 * This function invalidates iterators which were obtained before calling to it.
	 * @param child - reverse iterator of the child to remove.
	 * @return reverse iterator pointing to the previous child after removed one.
	 */
	widget_list::const_reverse_iterator erase(widget_list::const_reverse_iterator child);

	/**
	 * @brief Remove all child widgets.
	 * This function invalidates iterators which were obtained before calling to it.
	 */
	void clear();

	/**
	 * @brief Try get widget by id.
	 * It searches through the whole widget sub-hierarchy, not just direct children of this container.
	 * @param id - id of the child widget to look for.
	 * @param allow_itself - whether it is allowed to return itself in case id matches.
	 * @return pointer to widget with given id if found.
	 * @return nullptr if there is no widget with given id found.
	 */
	std::shared_ptr<widget> try_get_widget(
		std::string_view id, //
		bool allow_itself = true
	) noexcept final;

	/**
	 * @brief Get list of child widgets.
	 * @return List of child widgets.
	 */
	const widget_list& children() noexcept
	{
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
		return this->children_list.variable;
	}

	/**
	 * @brief Get constant list of child widgets.
	 * @return Constant list of child widgets.
	 */
	const const_widget_list& children() const noexcept
	{
		// TRACE(<< "sizeof(widget_list::value_type) = " << sizeof(widget_list::value_type) << std::endl)
		// TRACE(<< "sizeof(const_widget_list::value_type) = " << sizeof(const_widget_list::value_type) << std::endl)
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
		return this->children_list.constant;
	}

	/**
	 * @brief Find widget in the list of container's children.
	 * @param w - child widget to find.
	 * @return iterator for child widget.
	 * @return end iterator if given widget was not found from the list of container's children.
	 */
	widget_list::const_iterator find(const widget& w);

	/**
	 * @brief Find widget in the list of container's children.
	 * @param w - child widget to find.
	 * @return iterator for child widget.
	 * @return end iterator if given widget was not found from the list of container's children.
	 */
	const_widget_list::const_iterator find(const widget& w) const;

	/**
	 * @brief Get begin iterator into the children list.
	 * @return begin iterator into the children list.
	 */
	widget_list::const_iterator begin()
	{
		return this->children().begin();
	}

	/**
	 * @brief Get end iterator into the children list.
	 * @return end iterator into the children list.
	 */
	widget_list::const_iterator end()
	{
		return this->children().end();
	}

	/**
	 * @brief Get const begin iterator into the children list.
	 * @return const begin iterator into the children list.
	 */
	const_widget_list::const_iterator begin() const
	{
		return this->children().begin();
	}

	/**
	 * @brief Get const end iterator into the children list.
	 * @return const end iterator into the children list.
	 */
	const_widget_list::const_iterator end() const
	{
		return this->children().end();
	}

	/**
	 * @brief Get first child widget.
	 * @return first child widget.
	 */
	const widget_list::value_type& front()
	{
		return this->children().front();
	}

	/**
	 * @brief Get const first child widget.
	 * @return const first child widget.
	 */
	const const_widget_list::value_type& front() const
	{
		return this->children().front();
	}

	/**
	 * @brief Get last child widget.
	 * @return last child widget.
	 */
	const widget_list::value_type& back()
	{
		return this->children().back();
	}

	/**
	 * @brief Get const last child widget.
	 * @return const last child widget.
	 */
	const const_widget_list::value_type& back() const
	{
		return this->children().back();
	}

	/**
	 * @brief Get number of child widgets.
	 * @return number of child widgets.
	 */
	size_t size() const noexcept
	{
		return this->children().size();
	}

	/**
	 * @brief Check if container has no children.
	 * @return true in case the container has no any child widgets.
	 * @return false otherwise.
	 */
	bool empty() const noexcept
	{
		return this->size() == 0;
	}

	/**
	 * @brief Called when children list changes.
	 * This implementation invalidates layout and marks the GUI as dirty (children list change
	 * means the GUI needs re-layout and re-rendering).
	 */
	virtual void on_children_change()
	{
		this->invalidate_layout();
	}

	/**
	 * @brief Handler of enable state change.
	 * This implementation sets the same enabled state to all children of the container.
	 */
	void on_enabled_change() override;

	/**
	 * @brief Handler of resources reload request.
	 * This implementation will call reload() on each child widget.
	 */
	void on_reload() override;

	/**
	 * @brief Handle a probe (debug inspection) command.
	 * Overrides widget::probe(): handles the commands this class handles and
	 * delegates all other commands to the base implementation.
	 *
	 * Unknown commands are ignored and result in an empty response.
	 *
	 * Commands handled by the container class:
	 * - 'get_children' (non-fold): no parameters. The response contains a
	 *   single section named after this class which reports the number of
	 *   child widgets in a 'children_count' node.
	 * - 'get_tree' (non-fold): no parameters. The widget::probe() base
	 *   implementation produces the single section named after this container's
	 *   final (dynamic) class with the id (if any) and rect nodes; this override
	 *   adds a 'children' node to that section carrying the recursive get_tree
	 *   section of each child, so the response reports the whole widget subtree
	 *   rooted at this container.
	 * - 'for' (non-fold): run a probe command on another widget in the tree.
	 *   The 'for' node has exactly two children: an addressing node and
	 *   exactly one child which is the command to run. The addressing node is
	 *   either an 'index' node or an 'id' node.
	 *   - 'index': contains decimal child indices (0-based). The 1st index is
	 *     into the children of this container, the 2nd is into the children of
	 *     the widget reached by the 1st index, and so on.
	 *   - 'id': contains widget ids. The 1st id is looked up with
	 *     try_get_widget() on this container, the 2nd on the widget reached
	 *     for the 1st id, and so on.
	 *   An empty addressing node means this container itself. The command is
	 *   run on the widget at the end of the path and its probe response is
	 *   returned as is.
	 *   A malformed command format (no addressing node, both an 'index' and an
	 *   'id' node, more than one of either, more than one command, no command,
	 *   or, for the 'index' variant, an index value which cannot be parsed as
	 *   a number)
	 *   results in a single section named after this class containing an
	 *   'error' node with a 'malformed_command' node.
	 *   If a path step fails, the response is a single section named after
	 *   this class containing an 'error' node with an 'index' node (index
	 *   variant) or an 'id' node (id variant) carrying the path prefix
	 *   (including the failing step), followed by a reason node:
	 *   - 'not_found' (id variant) - no widget with the given id was found in
	 *     the widget hierarchy of the widget reached so far;
	 *   - 'not_a_container' (index variant) - the widget at the path step is
	 *     not a container;
	 *   - 'out_of_bound' (index variant) - the index exceeds the number of
	 *     children of the container at that path step; the actual number of
	 *     children follows the reason node.
	 *
	 * @param command - probe command.
	 * @return probe response.
	 */
	probe_response_set probe(const tml::tree& command) override;
};

template <class widget_type>
widget_type* widget::try_get_ancestor(const std::string& id)
{
	if (!this->parent()) {
		return nullptr;
	}

	auto p = dynamic_cast<widget_type*>(
		// down-cast to widget* because container can be privately inherited by widget_type
		// and in this case dynamic_cast to widget_type* will fail
		static_cast<widget*>(this->parent())
	);

	if (p) {
		if (id.empty() || p->id() == id) {
			return p;
		}
	}

	return this->parent()->try_get_ancestor<widget_type>(id);
}

template <typename widget_type>
std::shared_ptr<widget_type> widget::try_get_widget(bool allow_itself) noexcept
{
	if (allow_itself) {
		auto p = std::dynamic_pointer_cast<widget_type>(utki::make_shared_from(*this).to_shared_ptr());
		if (p) {
			return p;
		}
	}

	auto cont = dynamic_cast<container*>(this);
	if (cont) {
		for (const auto& c : cont->children()) {
			auto w = c.get().try_get_widget<widget_type>(true);
			if (w) {
				return w;
			}
		}
	}

	return nullptr;
}

template <class widget_type>
widget_type& widget::get_ancestor(const std::string& id)
{
	if (!this->parent()) {
		throw std::logic_error("widget::get_ancestor(): requested ancestor widget not found");
	}

	auto p = dynamic_cast<widget_type*>(
		// down-cast to widget* because container can be privately inherited by widget_type
		// and in this case dynamic_cast to widget_type* will fail
		static_cast<widget*>(this->parent())
	);

	if (p) {
		if (id.empty() || p->id() == id) {
			return *p;
		}
	}

	return this->parent()->get_ancestor<widget_type>(id);
}

template <typename widget_type>
widget_type& widget::get_widget(bool allow_itself)
{
	auto p = this->try_get_widget<widget_type>(allow_itself);
	if (p) {
		return *p;
	}

	throw std::logic_error("widget::get_widget_as(): requested widget type is not found");
}

template <class widget_type>
std::vector<utki::shared_ref<widget_type>> widget::get_all_widgets(bool allow_itself)
{
	std::vector<utki::shared_ref<widget_type>> ret;

	if (allow_itself) {
		if (auto p = dynamic_cast<widget_type*>(this)) {
			ret.push_back(utki::make_shared_from(*p));
		}
	}

	if (auto cont = dynamic_cast<container*>(this)) {
		for (auto& c : cont->children()) {
			auto res = c.get().get_all_widgets<widget_type>(true);
			ret.insert(ret.end(), std::make_move_iterator(res.begin()), std::make_move_iterator(res.end()));
		}
	}

	return ret;
}

namespace make {
utki::shared_ref<ruis::container> container(
	const utki::shared_ref<ruis::context>& context, //
	container::all_parameters params,
	widget_list children = {}
);

utki::shared_ref<ruis::container> pile(
	const utki::shared_ref<ruis::context>& context, //
	widget::all_parameters params,
	widget_list children = {}
);

utki::shared_ref<ruis::container> column(
	const utki::shared_ref<ruis::context>& context, //
	widget::all_parameters params,
	widget_list children = {}
);

utki::shared_ref<ruis::container> row(
	const utki::shared_ref<ruis::context>& context, //
	widget::all_parameters params,
	widget_list children = {}
);
} // namespace make
} // namespace ruis
