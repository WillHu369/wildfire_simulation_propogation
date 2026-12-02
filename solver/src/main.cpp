// Wildfire solver (simplified PROPAGATOR, Trucchia et al. 2020).
//
// Usage: wildfire_solver <scenario_dir> <output_dir> [--threads N]
//   scenario_dir: folder with settings.json and the per-cell CSV layers
//                 (e.g. inputs/examples/size_032/moisture_0), or that
//                 settings.json
//   output_dir:   where ignition_time_s.csv and metadata.json are written
//                 (e.g. outputs/serial/examples/size_032/moisture_0)
//   --threads N:  run the OpenMP parallel version with N threads (N >= 1).
//                 Without it, the serial version runs.

#include <chrono>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>

#include "config.hpp"
#include "io.hpp"
#include "simulation.hpp"
#include "simulation_parallel.hpp"

namespace {

void print_usage(const char* program) {
  std::cerr << "usage: " << program
            << " <scenario_dir> <output_dir> [--threads N]\n"
            << "  serial:   " << program
            << " inputs/examples/size_032/moisture_0"
               " outputs/serial/examples/size_032/moisture_0\n"
            << "  parallel: " << program
            << " inputs/examples/size_032/moisture_0"
               " outputs/parallel/examples/size_032/moisture_0 --threads 4\n";
}

// In:  text (string), e.g. "4"
// Out: int, the thread count, or 0 if text isn't a whole number >= 1
int parse_threads(const std::string& text) {
  try {
    std::size_t used = 0;
    const int value = std::stoi(text, &used);
    return (used == text.size() && value >= 1) ? value : 0;
  } catch (const std::exception&) {
    return 0;
  }
}

}  // namespace

int main(int argc, char** argv) {
  // threads = 0 means the serial version.
  int threads = 0;
  if (argc == 5 && std::string(argv[3]) == "--threads") {
    threads = parse_threads(argv[4]);
    if (threads == 0) {
      std::cerr << "error: --threads needs a whole number >= 1, got \""
                << argv[4] << "\"\n";
      return 2;
    }
  } else if (argc != 3) {
    print_usage(argv[0]);
    return 2;
  }
  const std::filesystem::path out_dir = argv[2];

  try {
    const wildfire::SimConfig cfg = wildfire::load_settings(argv[1]);
    for (const std::string& note : cfg.notes) {
      std::cout << "note: " << note << "\n";
    }
    const wildfire::Grid grid = wildfire::load_grid(cfg);

    // Only the simulation itself is timed, not reading or writing files.
    const auto start = std::chrono::steady_clock::now();
    const wildfire::SimResult result =
        threads == 0 ? wildfire::run_simulation(grid, cfg)
                     : wildfire::run_simulation_parallel(grid, cfg, threads);
    const auto stop = std::chrono::steady_clock::now();
    const double wall_s = std::chrono::duration<double>(stop - start).count();

    if (wildfire::timestep_too_coarse(result)) {
      const double share = 100.0 * static_cast<double>(result.short_crossings) /
                           static_cast<double>(result.successful_spreads);
      std::cerr << "warning: timestep_s = " << cfg.timestep_s
                << " s is too coarse for this run: " << share
                << "% of cell crossings took less than two timesteps (fastest "
                << result.min_travel_time_s
                << " s). Arrival times are rounded to whole steps, so the fire "
                   "will spread too slowly. Use a smaller timestep_s.\n";
    }

    std::filesystem::create_directories(out_dir);
    wildfire::write_grid_csv((out_dir / "ignition_time_s.csv").string(),
                             grid.rows, grid.cols, result.ignition_time_s);
    wildfire::write_metadata_json((out_dir / "metadata.json").string(), grid,
                                  cfg, result, wall_s, threads);

    const std::string mode =
        threads == 0 ? "serial"
                     : "parallel, " + std::to_string(threads) +
                           (threads == 1 ? " thread" : " threads");
    std::cout << cfg.scenario_name << ": grid " << grid.rows << " x "
              << grid.cols << ", " << result.cells_ignited
              << " cells ignited, simulated " << result.end_time_s << " s in "
              << result.steps << " steps"
              << (result.hit_max_duration ? " (hit max duration)" : "")
              << ", compute " << wall_s << " s (" << mode << ")\n"
              << "outputs written to " << out_dir.string() << "\n";
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
  return 0;
}
