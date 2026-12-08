# N.A.A.G. Concurrency & Asynchronous Execution (`Doc/CONCURRENCY.md`)

## 1. Architecture Audit
A single `NVM` instance holds mutable `stack_`, `frames_`, `loadedModules_`, and `tryHandlers_`. Collection values (`ListPtr`, `DictPtr`, `TablePtr`) use `std::shared_ptr` without per-object locks. Mutating shared collections across threads without synchronization is unsafe.

## 2. Chosen Concurrency Model: Isolated Worker-VM Tasks
`task_box` implements **message-isolated worker tasks**:
- Each `task_spawn(fnName, args)` deep-clones arguments and copies `BytecodeChunk` + `loadedModules_` into a **fresh, isolated `NVM` instance** on a worker thread (capped at 64 active tasks).
- No `ListPtr`, `DictPtr`, or `TablePtr` is shared between caller and task — mutating a list inside a task never affects the caller.
- Exceptions thrown inside a task are captured and re-thrown in the caller when `task_wait(id)` is invoked (catchable via `try/pakdo`).
- `task_cancel(id)` sets a cooperative atomic cancellation flag checked at the VM instruction dispatch loop (`Task cancelled`).
- All active tasks are joined cleanly on process/task-store teardown.

## 3. API (`lao "task_box"`)
- `task_spawn(fn_name, args_list)` -> returns numeric task handle (`>= 1`).
- `task_wait(task_id)` -> blocks until task finishes and returns its result (or throws task error).
- `task_done(task_id)` -> returns `sahi` if finished, `galat` otherwise.
- `task_cancel(task_id)` -> requests cooperative cancellation of a running task.

## 4. Remaining Work
- True shared-memory channels / actor mailboxes.
- Non-blocking async I/O event loop (`async`/`await` syntax).
- ThreadSanitizer (`-fsanitize=thread`) verification on Linux CI.
