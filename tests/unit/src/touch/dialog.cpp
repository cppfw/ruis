#include <functional>
#include <memory>

#include <ruis/gui.hpp>
#include <ruis/util/events.hpp>
#include <ruis/util/key.hpp>
#include <ruis/util/widget_list.hpp>
#include <ruis/widget/container.hpp>
#include <ruis/widget/group/touch/dialog.hpp>
#include <tst/check.hpp>
#include <tst/set.hpp>

#include "../../../harness/util/dummy_context.hpp"

namespace {

// A post-to-UI-thread implementation which runs the posted procedure immediately (synchronously).
// dialog::close() posts the actual removal to the UI thread, so the test context must run it for
// the dialog to actually get closed.
std::function<void(std::function<void()>)> run_posted_immediately()
{
	return [](std::function<void()> proc) {
		proc();
	};
}

} // namespace

namespace {

const tst::set set("touch_dialog", [](tst::suite& suite) {
	suite.add("escape_closes_focused_dialog", [] {
		auto ctx = make_dummy_context(run_posted_immediately());
		auto root = utki::make_shared<ruis::container>(ctx, ruis::container::all_parameters(), ruis::widget_list{});
		auto gui = std::make_unique<ruis::gui>(ctx);

		auto dialog = ruis::touch::make::dialog(ctx, ruis::touch::dialog::all_parameters{}, ruis::widget_list{});
		root.get().push_back(dialog);

		// give the dialog keyboard focus so that the Escape key is routed to it
		dialog.get().focus();

		gui->send_key(ruis::button_action::press, ruis::key::escape);

		// the dialog is closed and removed from its parent
		tst::check(dialog.get().parent() == nullptr, SL);
	});

	suite.add("other_key_does_not_close_dialog", [] {
		auto ctx = make_dummy_context(run_posted_immediately());
		auto root = utki::make_shared<ruis::container>(ctx, ruis::container::all_parameters(), ruis::widget_list{});
		auto gui = std::make_unique<ruis::gui>(ctx);

		auto dialog = ruis::touch::make::dialog(ctx, ruis::touch::dialog::all_parameters{}, ruis::widget_list{});
		root.get().push_back(dialog);

		dialog.get().focus();

		bool default_handler_called = false;
		gui->default_key_handler = [&](ruis::key_event) {
			default_handler_called = true;
		};

		// a key other than Escape is not consumed by the dialog: it propagates up to the root
		// (reaching the default key handler) and the dialog stays open
		gui->send_key(ruis::button_action::press, ruis::key::enter);

		tst::check(dialog.get().parent() != nullptr, SL);
		tst::check(default_handler_called, SL);
	});

	suite.add("escape_propagates_from_focused_child", [] {
		auto ctx = make_dummy_context(run_posted_immediately());
		auto root = utki::make_shared<ruis::container>(ctx, ruis::container::all_parameters(), ruis::widget_list{});
		auto gui = std::make_unique<ruis::gui>(ctx);

		// a plain container is used as the focused child to avoid pulling in a widget (e.g. a text
		// input) which would require font resources; key propagation does not depend on the widget type
		auto child = utki::make_shared<ruis::container>(ctx, ruis::container::all_parameters(), ruis::widget_list{});
		auto dialog = ruis::touch::make::dialog(
			ctx, //
			ruis::touch::dialog::all_parameters{}, //
			ruis::widget_list{child}
		);
		root.get().push_back(dialog);

		// focus the child inside the dialog (it takes focus away from the dialog)
		child.get().focus();
		tst::check(child.get().is_focused(), SL);

		// Escape pressed while the child is focused propagates up the widget tree to the dialog,
		// which closes it
		gui->send_key(ruis::button_action::press, ruis::key::escape);

		tst::check(dialog.get().parent() == nullptr, SL);
	});
});
} // namespace
