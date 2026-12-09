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

#include "updater.hpp"

#include <utki/time.hpp>

#include "updateable.hpp"

using namespace ruis;

decltype(updater::get_ticks_ms) updater::get_default_get_ticks_ms()
{
	return []() {
		return utki::get_ticks_ms();
	};
}

void updater::start(
	const utki::shared_ref<updateable>& u, //
	uint16_t dt_ms
)
{
	if (u.get().is_updating()) {
		throw std::logic_error("updater::start(): updateable is already being updated");
	}

	u.get().dt = dt_ms;
	u.get().started_at = this->get_ticks_ms();
	u.get().updating = true;
	u.get().pending_addition = true;

	this->to_add.push_front(u.to_shared_ptr()); // TODO: add weak_ptr
}

void updater::stop(updateable& u) noexcept
{
	if (u.queue) {
		u.queue->erase(u.iter);
		u.queue = nullptr;
	} else if (u.pending_addition) {
		this->remove_from_to_add(&u);
	}

	u.updating = false;
}

void updater::remove_from_to_add(updateable* u)
{
	utki::assert(u->pending_addition, SL);
	for (auto i = this->to_add.begin(); i != this->to_add.end(); ++i) {
		if ((*i).operator->() == u) {
			utki::assert((*i)->pending_addition, SL);
			u->pending_addition = false;
			this->to_add.erase(i);
			return;
		}
	}
}

updater::update_queue::iterator updater::update_queue::insert(const update_queue_item& p)
{
	if (this->size() == 0 || this->back().ends_at <= p.ends_at) {
		this->push_back(p);
		return std::prev(this->end());
	}

	// otherwise, go from the beginning
	for (auto i = this->begin(); i != this->end(); ++i) {
		if (i->ends_at >= p.ends_at) {
			return this->list::insert(i, p); // inserts before iterator
		}
	}

	utki::assert(false, SL);
	return this->end();
}

void updater::add_pending()
{
	while (this->to_add.size() != 0) {
		update_queue_item p;

		p.ends_at = this->to_add.front()->ends_at();
		p.updateable = this->to_add.front();

		if (p.ends_at < this->last_updated_timestamp) {
			// std::cout << "updater::add_pending(): inserted to inactive queue" << std::endl;
			this->to_add.front()->queue = this->inactive_queue;
			this->to_add.front()->iter = this->inactive_queue->insert(p);
		} else {
			// std::cout << "updater::add_pending(): inserted to active queue" << std::endl;
			this->to_add.front()->queue = this->active_queue;
			this->to_add.front()->iter = this->active_queue->insert(p);
		}

		this->to_add.front()->pending_addition = false;

		this->to_add.pop_front();
	}
}

void updater::update_updateable(const std::shared_ptr<ruis::updateable>& u)
{
	// if weak ref gave invalid strong ref
	if (!u) {
		return;
	}

	// at this point updateable is removed from update queue, so set it to nullptr
	u->queue = nullptr;

	this->any_updated = true;

	u->update(this->last_updated_timestamp - u->started_at);

	// if not stopped during update, and not started again, then add it back
	if (u->is_updating() && !u->pending_addition) {
		u->started_at = this->last_updated_timestamp;
		u->pending_addition = true;
		this->to_add.push_back(u);
	}
}

uint32_t updater::update()
{
	this->any_updated = false;

	uint32_t cur_ticks = this->get_ticks_ms();

	// std::cout << "updater::update(): invoked" << std::endl;

	this->add_pending(); // add pending before updating this->last_updated_timestamp

	// check if there is a warp around
	if (cur_ticks < this->last_updated_timestamp) {
		this->last_updated_timestamp = cur_ticks;

		// std::cout << "updater::update(): time has warped, this->active_queue->size() = " <<
		// this->active_queue->size() << std::endl;

		// if time has warped, then all updateables from active queue have expired.
		while (this->active_queue->size() != 0) {
			this->update_updateable(this->active_queue->pop_front());
		}

		std::swap(this->active_queue, this->inactive_queue);
	} else {
		this->last_updated_timestamp = cur_ticks;
	}
	utki::assert(this->last_updated_timestamp == cur_ticks, SL);

	// std::cout << "updater::update(): this->active_queue->size() = " << this->active_queue->size() << std::endl;

	while (this->active_queue->size() != 0) {
		if (this->active_queue->front().ends_at > cur_ticks) {
			break;
		}
		this->update_updateable(this->active_queue->pop_front());
	}

	this->add_pending(); // after updating need to add recurring updateables if any

	// after updating all the stuff some time has passed, so might need to correct the time need to wait

	uint32_t closest_time_point = 0;
	if (this->active_queue->size() != 0) {
		utki::assert(cur_ticks <= this->active_queue->front().ends_at, SL);
		closest_time_point = this->active_queue->front().ends_at;
	} else if (this->inactive_queue->size() != 0) {
		utki::assert(cur_ticks > this->inactive_queue->front().ends_at, SL);
		closest_time_point = this->inactive_queue->front().ends_at;
	} else {
		return uint32_t(-1);
	}

	uint32_t uncorrected_dt = closest_time_point - cur_ticks;

	uint32_t correction = this->get_ticks_ms() - cur_ticks;

	if (correction >= uncorrected_dt) {
		return 0;
	} else {
		uncorrected_dt -= correction;

		constexpr auto minimum_wait_time_ms = 5;
		if (0 < uncorrected_dt && uncorrected_dt < minimum_wait_time_ms) {
			uncorrected_dt = minimum_wait_time_ms; // wait for 5 ms at least, if not 0.
		}

		return uncorrected_dt;
	}
}
