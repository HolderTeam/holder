#pragma once

#include <cstddef>

namespace holder::api {

struct ConcurrencyProfile {
  std::size_t io_threads = 1;
  std::size_t ingress_workers = 1;
  // Each saves one project at a time, so this is how many projects can be stuck before saves in
  // the others wait.
  std::size_t save_workers = 4;
  std::size_t general_workers = 3;
  // How many of the general workers background work may hold at once. The rest stay free for the
  // person at the screen, however slow a network or a model is.
  std::size_t background_limit = 2;
  // Each syncs one project at a time, so a server that never answers holds up only its projects'
  // syncs while another worker is free.
  std::size_t sync_workers = 2;
  // Nudges hold at most one of these, so a question someone asked doesn't wait for them all.
  std::size_t model_workers = 2;
  // Derived data, such as term statistics: one low-priority worker that gives way to saves.
  std::size_t derived_workers = 1;
  std::size_t writer_workers = 1;
};

} // namespace holder::api
