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

#include <tuple>

#include "../../base/color_widget.hpp"
#include "../../base/containing_widget.hpp"
#include "../../label/padding.hpp"
#include "../../label/rectangle.hpp"

namespace ruis::touch {

/**
 * @brief Modal dialog widget.
 * The dialog encapsulates the common (chrome) parts of a modal dialog:
 * - a dimming background covering the whole area of the dialog,
 * - a click proxy which closes the dialog when a click outside of the dialog panel occurs,
 * - handling of the Escape key press which closes the dialog (see on_key()),
 * - a styled panel background (with margin, padding, color and corner radii) containing the dialog content.
 * The dialog is meant to be shown on top of the overlay (see ruis::overlay) and by default it fills
 * the whole area it is placed into.
 * The dialog content is supplied as a widget_list to the constructor and is laid out according to the
 * supplied container parameters.
 */
// Even though container is inherited privately, the std::enable_shared_from_this base is still accessable via
// public inheritance of widget. So, the linter complaint is false-positive, suppress it.
// NOLINTNEXTLINE(bugprone-incorrect-enable-shared-from-this, "false-positive")
class dialog :
	public virtual widget, //
	private container,
	public containing_widget
{
public:
	struct specific_parameters {
		/**
		 * @brief Margin between the dialog panel and the edge of the dialog area.
		 * Defaults to the 'len_gap_big' style value if undefined.
		 */
		ruis::padding::specific_parameters margin_params;
	};

	struct parameters {
		/**
		 * @brief Color of the dialog panel background.
		 * Defaults to the 'color_panel' style value if undefined.
		 */
		styled<ruis::color> color;

		/**
		 * @brief Dialog panel background rectangle parameters.
		 *   - corner_radii defaults to the 'len_gap_big' style value if undefined.
		 *   - stroke_width defaults to 0 (filled rectangle) if undefined.
		 *   - padding borders: left/right default to 'len_gap', top/bottom to 'len_gap_big' if undefined.
		 */
		ruis::rectangle::parameters rectangle;

		specific_parameters specific;
	};

	struct all_parameters {
		ruis::layout_parameters layout_params;
		ruis::widget::parameters widget;
		parameters params;
	};

private:
	// 'chrome' is the result of building the dialog chrome: the chrome widgets to be added to the
	// dialog along with the panel's content container which holds the dialog contents.
	dialog(
		const utki::shared_ref<ruis::context>& context, //
		all_parameters& params, //
		std::tuple<widget_list, std::reference_wrapper<ruis::container>> chrome
	);

public:
	dialog(
		const utki::shared_ref<ruis::context>& context, //
		all_parameters params,
		widget_list children
	);

	dialog(const dialog&) = delete;
	dialog& operator=(const dialog&) = delete;

	dialog(dialog&&) = delete;
	dialog& operator=(dialog&&) = delete;

	~dialog() override = default;

	/**
	 * @brief Close the dialog.
	 * Removes the dialog widget from its parent.
	 */
	void close();

	/**
	 * @brief Handle keyboard key event.
	 * Closes the dialog when the Escape key is pressed.
	 * @param e - key event information.
	 * @return 'consumed' when the Escape key is pressed, 'propagate' otherwise.
	 */
	event_status on_key(const ruis::key_event& e) override;
};

namespace make {
/**
 * @brief Construct 'dialog' widget.
 * Default content layout is column.
 * @param context - ruis context.
 * @param params - 'dialog' widget parameters.
 * @param children - contents of the constructed 'dialog' widget.
 * @return newly constructed 'dialog' widget.
 */
utki::shared_ref<ruis::touch::dialog> dialog(
	const utki::shared_ref<context>& context, //
	dialog::all_parameters params,
	widget_list children
);
} // namespace make

} // namespace ruis::touch