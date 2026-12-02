#pragma once

#include <poll.h>

#include <cstddef>
#include <functional>
#include <map>
#include <vector>

namespace tiny {

//! The number of descriptors for `poll()`: its type is an unsigned int on the
//! BSD systems and an unsigned long on Linux, so a plain cast is useless on
//! one of them
nfds_t poll_count(const std::vector<pollfd>& fds);

/**
 * @short File descriptors of the event loop that are served when they are ready.
 *
 * The loop asks `prepare()` for the descriptors to add to its `poll()` and
 * gives the result of the `poll()` to `dispatch()`, the same way `Timers` is
 * used. The functions are called from the loop, so they may add and remove
 * watches, also their own.
 */
class FdWatch {
  public:
    using Id = unsigned long;

    /**
     * @short Call `function` when `fd` can be read (also at the end of the file
     * and on an error, so the function sees the EOF).
     *
     * `events` are the events of `poll()` that are waited for: `POLLOUT` calls
     * the function when the descriptor takes data again. The descriptor stays
     * the property of the caller, which must `remove()` the watch before it
     * closes it. Returns the id for `remove()`.
     */
    Id add(int fd, std::function<void()> function, short events = POLLIN);

    //! Stop watching; false if the id is not (or no more) watched
    bool remove(Id id);

    //! Append the descriptors to `fds`, `ids` gets the ids of the new items
    void prepare(std::vector<pollfd>& fds, std::vector<Id>& ids) const;

    /**
     * @short Call the functions of the descriptors that are ready.
     *
     * `fds` and `ids` are the arrays of `prepare()` after `poll()`, `first`
     * is the index in `fds` where the items of `prepare()` start. Returns how
     * many functions were called.
     */
    int dispatch(const std::vector<pollfd>& fds, const std::vector<Id>& ids,
                 size_t first);

    bool empty() const { return items.empty(); }

  private:
    struct Item {
        int fd = -1;
        short events = POLLIN;
        std::function<void()> function;
    };

    Id next_id = 1;
    std::map<Id, Item> items;
};

} // namespace tiny
