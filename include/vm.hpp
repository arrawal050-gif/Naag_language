#pragma once

#include "bytecode.hpp"

#include <atomic>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace naag {

struct CallFrame {
  const std::vector<Instruction> *code = nullptr;
  size_t ip = 0;
  std::unordered_map<std::string, Value> locals;
  std::string functionName = "<shuru>";
};

struct TryHandler {
  size_t frameDepth = 0;
  size_t catchIp = 0;
  size_t stackSize = 0;
};

enum class DebugAction {
  CONTINUE,
  STEP_IN,
  STEP_OVER,
  QUIT
};

struct DebugSnapshot {
  int line = 0;
  size_t frameDepth = 0;
  std::string functionName;
};

using DebugHook = std::function<DebugAction(const DebugSnapshot &snap,
                                            const std::vector<CallFrame> &frames)>;

class NVM {
public:
  static constexpr size_t kMaxCallDepth = 1000;
  static constexpr size_t kMaxStackSize = 65536;
  static constexpr size_t kMaxCollectionSize = 1000000;

  void setDebugHook(DebugHook hook);
  void setStopOnEntry(bool stop);
  void setBreakpoints(const std::unordered_set<int> &lines);
  void addBreakpoint(int line);
  void removeBreakpoint(int line);
  const std::unordered_set<int> &getBreakpoints() const { return breakpoints_; }

  void execute(const BytecodeChunk &chunk, bool resetState = true);
  void setExternalCancelFlag(const std::atomic<bool> *flag) { cancelFlag_ = flag; }
  void setProfilingEnabled(bool enabled) { profilingEnabled_ = enabled; }
  void printProfileReport() const;

private:
  std::vector<Value> stack_;
  std::vector<CallFrame> frames_;
  std::unordered_set<std::string> loadedModules_;
  std::vector<TryHandler> tryHandlers_;

  DebugHook debugHook_;
  std::unordered_set<int> breakpoints_;
  DebugAction debugAction_ = DebugAction::CONTINUE;
  size_t stepTargetDepth_ = 0;
  int lastDebugLine_ = -1;
  bool stopRequested_ = false;
  const std::atomic<bool> *cancelFlag_ = nullptr;
  bool profilingEnabled_ = false;
  uint64_t totalInstructions_ = 0;
  std::unordered_map<std::string, uint64_t> fnCallCounts_;

  void runUntilDepth(const BytecodeChunk &chunk, size_t stopDepth);
  Value invokeFunction(const BytecodeChunk &chunk, const std::string &fnName,
                       const std::vector<Value> &args, int line);
  Value pop(int line);
  size_t validateListIndex(const Value &indexVal, size_t size, int line);
  [[noreturn]] void runtimeError(int line, const std::string &message);
};

} // namespace naag
