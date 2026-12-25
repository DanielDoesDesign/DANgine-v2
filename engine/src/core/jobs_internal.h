#pragma once
// Engine-side lifetime of the global job system (engine.cpp).

namespace dangine {
void startEngineJobs(); // starts jobs(), registers ld_budget_ms and the jobs_* watches
void pumpEngineJobs();  // once a frame: commits within ld_budget_ms
void stopEngineJobs();  // drops pending jobs and joins the workers
} // namespace dangine
