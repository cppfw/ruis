#pragma once

#include <functional>

#include <ruis/context.hpp>

utki::shared_ref<ruis::context> make_dummy_context();

/**
 * @brief Create a dummy context with a custom post_to_ui_thread implementation.
 * Use this when the code under test posts work to the UI thread (e.g. dialog::close()) and the
 * test needs that work to run. Passing a function which invokes the procedure immediately makes
 * such work run synchronously.
 * @param post_to_ui_thread_function - the post-to-UI-thread implementation to use.
 * @return the created context.
 */
utki::shared_ref<ruis::context> make_dummy_context(std::function<void(std::function<void()>)> post_to_ui_thread_function
);
