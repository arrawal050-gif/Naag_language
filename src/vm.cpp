#include "vm.hpp"
#include "stdlib.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <random>
#include <stdexcept>
#include <thread>

namespace naag {

Value NVM::pop(int line) {
    if (stack_.empty()) {
        runtimeError(line, "Internal VM stack khali ho gaya.");
    }
    Value val = std::move(stack_.back());
    stack_.pop_back();
    return val;
}

void NVM::runtimeError(int line, const std::string& message) {
    throw std::runtime_error("Runtime Error (Line " + std::to_string(line) + "): " + message);
}

size_t NVM::validateListIndex(const Value& indexVal, size_t size, int line) {
    if (!std::holds_alternative<double>(indexVal)) {
        runtimeError(line, "List index ek number hona chahiye.");
    }
    double d = std::get<double>(indexVal);
    if (d < 0.0 || std::floor(d) != d) {
        runtimeError(line, "List index negative ya decimal nahi ho sakta: " + valueToString(indexVal));
    }
    size_t idx = static_cast<size_t>(d);
    if (idx >= size) {
        runtimeError(line, "List index out of range hai (index: " + std::to_string(idx) +
                           ", size: " + std::to_string(size) + ").");
    }
    return idx;
}

void NVM::setDebugHook(DebugHook hook) {
    debugHook_ = std::move(hook);
}

void NVM::setStopOnEntry(bool stop) {
    debugAction_ = stop ? DebugAction::STEP_IN : DebugAction::CONTINUE;
}

void NVM::setBreakpoints(const std::unordered_set<int>& lines) {
    breakpoints_ = lines;
}

void NVM::addBreakpoint(int line) {
    breakpoints_.insert(line);
}

void NVM::removeBreakpoint(int line) {
    breakpoints_.erase(line);
}

void NVM::execute(const BytecodeChunk& chunk, bool resetState) {
    stack_.clear();
    tryHandlers_.clear();
    lastDebugLine_ = -1;
    stopRequested_ = false;
    if (resetState || frames_.empty()) {
        frames_.clear();
        loadedModules_.clear();
        frames_.push_back(CallFrame{&chunk.code, 0, {}, "<shuru>"});
    } else {
        frames_.resize(1);
        frames_[0].code = &chunk.code;
        frames_[0].ip = 0;
    }

    StdLib::setFunctionInvoker([this, &chunk](const std::string& fnName,
                                             const std::vector<Value>& args,
                                             int line) -> Value {
        return invokeFunction(chunk, fnName, args, line);
    });

    runUntilDepth(chunk, 0);
}

Value NVM::invokeFunction(const BytecodeChunk& chunk, const std::string& fnName,
                          const std::vector<Value>& args, int line) {
    const FunctionInfo* targetFn = nullptr;
    for (const auto& fn : chunk.functions) {
        if (fn.name == fnName) {
            targetFn = &fn;
            break;
        }
    }
    if (!targetFn) {
        runtimeError(line, "Route callback function '" + fnName + "' nahi mila.");
    }
    if (frames_.size() >= kMaxCallDepth) {
        runtimeError(line, "Stack overflow! Recursion bohot zyada gehra ho gaya.");
    }

    size_t stopDepth = frames_.size();
    CallFrame newFrame;
    newFrame.code = &targetFn->code;
    newFrame.ip = 0;
    newFrame.functionName = targetFn->name;
    for (size_t i = 0; i < targetFn->arity && i < args.size(); ++i) {
        newFrame.locals[targetFn->params[i]] = args[i];
    }
    frames_.push_back(std::move(newFrame));

    runUntilDepth(chunk, stopDepth);

    if (stack_.empty()) {
        return nullptr;
    }
    return pop(line);
}

void NVM::runUntilDepth(const BytecodeChunk& chunk, size_t stopDepth) {
    while (frames_.size() > stopDepth && !stopRequested_) {
        CallFrame& frame = frames_.back();
        if (frame.ip >= frame.code->size()) {
            frames_.pop_back();
            continue;
        }
        const Instruction& instr = (*frame.code)[frame.ip];
        int line = instr.line;

        if (debugHook_ && line > 0 && line != lastDebugLine_ && instr.op != OpCode::OP_HALT) {
            bool hitBp = (breakpoints_.find(line) != breakpoints_.end());
            bool stepIn = (debugAction_ == DebugAction::STEP_IN);
            bool stepOver = (debugAction_ == DebugAction::STEP_OVER && frames_.size() <= stepTargetDepth_);
            if (hitBp || stepIn || stepOver) {
                lastDebugLine_ = line;
                DebugSnapshot snap{line, frames_.size(), frame.functionName};
                DebugAction act = debugHook_(snap, frames_);
                if (act == DebugAction::QUIT) {
                    stopRequested_ = true;
                    return;
                }
                if (act == DebugAction::STEP_OVER) {
                    stepTargetDepth_ = frames_.size();
                }
                debugAction_ = act;
            }
        }

        ++frame.ip;

        try {
            switch (instr.op) {
                case OpCode::OP_PUSH_CONST: {
                    if (instr.operand >= chunk.constants.size()) {
                        runtimeError(line, "Invalid constant pool index.");
                    }
                    stack_.push_back(chunk.constants[instr.operand]);
                    break;
                }
                case OpCode::OP_PUSH_TRUE:
                    stack_.emplace_back(true);
                    break;
                case OpCode::OP_PUSH_FALSE:
                    stack_.emplace_back(false);
                    break;
                case OpCode::OP_PUSH_NULL:
                    stack_.emplace_back(nullptr);
                    break;
                case OpCode::OP_LOAD_VAR: {
                    if (instr.operand >= chunk.constants.size() ||
                        !std::holds_alternative<std::string>(chunk.constants[instr.operand])) {
                        runtimeError(line, "Invalid variable name constant.");
                    }
                    const std::string& name = std::get<std::string>(chunk.constants[instr.operand]);
                    auto it = frames_.back().locals.find(name);
                    if (it != frames_.back().locals.end()) {
                        stack_.push_back(it->second);
                    } else {
                        auto git = frames_.front().locals.find(name);
                        if (git == frames_.front().locals.end()) {
                            runtimeError(line, "Variable '" + name + "' define nahi kiya gaya hai.");
                        }
                        stack_.push_back(git->second);
                    }
                    break;
                }
                case OpCode::OP_STORE_VAR: {
                    if (instr.operand >= chunk.constants.size() ||
                        !std::holds_alternative<std::string>(chunk.constants[instr.operand])) {
                        runtimeError(line, "Invalid variable name constant.");
                    }
                    const std::string& name = std::get<std::string>(chunk.constants[instr.operand]);
                    Value val = pop(line);
                    frames_.back().locals[name] = std::move(val);
                    break;
                }
                case OpCode::OP_ADD: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (std::holds_alternative<std::string>(a) || std::holds_alternative<std::string>(b)) {
                        stack_.emplace_back(valueToString(a) + valueToString(b));
                    } else if (std::holds_alternative<double>(a) && std::holds_alternative<double>(b)) {
                        stack_.emplace_back(std::get<double>(a) + std::get<double>(b));
                    } else {
                        runtimeError(line, "'+' sirf numbers ya text ke saath kaam karta hai.");
                    }
                    break;
                }
                case OpCode::OP_SUB: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (!std::holds_alternative<double>(a) || !std::holds_alternative<double>(b)) {
                        runtimeError(line, "'-' sirf numbers ke saath kaam karta hai.");
                    }
                    stack_.emplace_back(std::get<double>(a) - std::get<double>(b));
                    break;
                }
                case OpCode::OP_MUL: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (!std::holds_alternative<double>(a) || !std::holds_alternative<double>(b)) {
                        runtimeError(line, "'*' sirf numbers ke saath kaam karta hai.");
                    }
                    stack_.emplace_back(std::get<double>(a) * std::get<double>(b));
                    break;
                }
                case OpCode::OP_DIV: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (!std::holds_alternative<double>(a) || !std::holds_alternative<double>(b)) {
                        runtimeError(line, "'/' sirf numbers ke saath kaam karta hai.");
                    }
                    double denom = std::get<double>(b);
                    if (denom == 0.0) {
                        runtimeError(line, "Zero (0) se divide nahi kar sakte!");
                    }
                    stack_.emplace_back(std::get<double>(a) / denom);
                    break;
                }
                case OpCode::OP_MOD: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (!std::holds_alternative<double>(a) || !std::holds_alternative<double>(b)) {
                        runtimeError(line, "'%' sirf numbers ke saath kaam karta hai.");
                    }
                    double denom = std::get<double>(b);
                    if (denom == 0.0) {
                        runtimeError(line, "Zero (0) se modulo (%) nahi kar sakte!");
                    }
                    stack_.emplace_back(std::fmod(std::get<double>(a), denom));
                    break;
                }
                case OpCode::OP_POW: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (!std::holds_alternative<double>(a) || !std::holds_alternative<double>(b)) {
                        runtimeError(line, "'**' sirf numbers ke saath kaam karta hai.");
                    }
                    stack_.emplace_back(std::pow(std::get<double>(a), std::get<double>(b)));
                    break;
                }
                case OpCode::OP_RANDOM: {
                    Value maxVal = pop(line);
                    Value minVal = pop(line);
                    if (!std::holds_alternative<double>(minVal) || !std::holds_alternative<double>(maxVal)) {
                        runtimeError(line, "'random_num(min, max)' ke liye numbers chahiye.");
                    }
                    double mn = std::get<double>(minVal);
                    double mx = std::get<double>(maxVal);
                    if (mn > mx) {
                        runtimeError(line, "'random_num(min, max)' mein min, max se bada nahi ho sakta.");
                    }
                    static thread_local std::mt19937 rng(std::random_device{}());
                    if (std::floor(mn) == mn && std::floor(mx) == mx) {
                        std::uniform_int_distribution<long long> dist(
                            static_cast<long long>(mn), static_cast<long long>(mx));
                        stack_.emplace_back(static_cast<double>(dist(rng)));
                    } else {
                        std::uniform_real_distribution<double> dist(mn, mx);
                        stack_.emplace_back(dist(rng));
                    }
                    break;
                }
                case OpCode::OP_NEG: {
                    Value a = pop(line);
                    if (!std::holds_alternative<double>(a)) {
                        runtimeError(line, "Unary '-' sirf number par lagaya ja sakta hai.");
                    }
                    stack_.emplace_back(-std::get<double>(a));
                    break;
                }
                case OpCode::OP_NOT: {
                    Value a = pop(line);
                    stack_.emplace_back(!isTruthy(a));
                    break;
                }
                case OpCode::OP_EQ: {
                    Value b = pop(line);
                    Value a = pop(line);
                    stack_.emplace_back(a == b);
                    break;
                }
                case OpCode::OP_NEQ: {
                    Value b = pop(line);
                    Value a = pop(line);
                    stack_.emplace_back(a != b);
                    break;
                }
                case OpCode::OP_GT: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (std::holds_alternative<double>(a) && std::holds_alternative<double>(b)) {
                        stack_.emplace_back(std::get<double>(a) > std::get<double>(b));
                    } else if (std::holds_alternative<std::string>(a) && std::holds_alternative<std::string>(b)) {
                        stack_.emplace_back(std::get<std::string>(a) > std::get<std::string>(b));
                    } else {
                        runtimeError(line, "'>' comparison ke liye dono values ek hi type (number ya text) ki honi chahiye.");
                    }
                    break;
                }
                case OpCode::OP_LT: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (std::holds_alternative<double>(a) && std::holds_alternative<double>(b)) {
                        stack_.emplace_back(std::get<double>(a) < std::get<double>(b));
                    } else if (std::holds_alternative<std::string>(a) && std::holds_alternative<std::string>(b)) {
                        stack_.emplace_back(std::get<std::string>(a) < std::get<std::string>(b));
                    } else {
                        runtimeError(line, "'<' comparison ke liye dono values ek hi type (number ya text) ki honi chahiye.");
                    }
                    break;
                }
                case OpCode::OP_GTE: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (std::holds_alternative<double>(a) && std::holds_alternative<double>(b)) {
                        stack_.emplace_back(std::get<double>(a) >= std::get<double>(b));
                    } else if (std::holds_alternative<std::string>(a) && std::holds_alternative<std::string>(b)) {
                        stack_.emplace_back(std::get<std::string>(a) >= std::get<std::string>(b));
                    } else {
                        runtimeError(line, "'>=' comparison ke liye dono values ek hi type (number ya text) ki honi chahiye.");
                    }
                    break;
                }
                case OpCode::OP_LTE: {
                    Value b = pop(line);
                    Value a = pop(line);
                    if (std::holds_alternative<double>(a) && std::holds_alternative<double>(b)) {
                        stack_.emplace_back(std::get<double>(a) <= std::get<double>(b));
                    } else if (std::holds_alternative<std::string>(a) && std::holds_alternative<std::string>(b)) {
                        stack_.emplace_back(std::get<std::string>(a) <= std::get<std::string>(b));
                    } else {
                        runtimeError(line, "'<=' comparison ke liye dono values ek hi type (number ya text) ki honi chahiye.");
                    }
                    break;
                }
                case OpCode::OP_AND: {
                    Value b = pop(line);
                    Value a = pop(line);
                    stack_.emplace_back(isTruthy(a) && isTruthy(b));
                    break;
                }
                case OpCode::OP_OR: {
                    Value b = pop(line);
                    Value a = pop(line);
                    stack_.emplace_back(isTruthy(a) || isTruthy(b));
                    break;
                }
                case OpCode::OP_PRINT: {
                    Value val = pop(line);
                    std::cout << valueToString(val) << '\n';
                    break;
                }
                case OpCode::OP_INPUT: {
                    Value prompt = pop(line);
                    std::cout << valueToString(prompt) << std::flush;
                    std::string input;
                    if (!std::getline(std::cin, input)) {
                        input.clear();
                    }
                    stack_.emplace_back(std::move(input));
                    break;
                }
                case OpCode::OP_TO_NUMBER: {
                    Value val = pop(line);
                    if (std::holds_alternative<double>(val)) {
                        stack_.push_back(val);
                    } else if (std::holds_alternative<bool>(val)) {
                        stack_.emplace_back(std::get<bool>(val) ? 1.0 : 0.0);
                    } else if (std::holds_alternative<std::string>(val)) {
                        const std::string& s = std::get<std::string>(val);
                        try {
                            size_t idx = 0;
                            double d = std::stod(s, &idx);
                            while (idx < s.size() && std::isspace(static_cast<unsigned char>(s[idx]))) {
                                ++idx;
                            }
                            if (idx != s.size()) {
                                runtimeError(line, "Text '" + s + "' ko number mein nahi badal sakte.");
                            }
                            stack_.emplace_back(d);
                        } catch (const std::runtime_error&) {
                            throw;
                        } catch (...) {
                            runtimeError(line, "Text '" + s + "' ko number mein nahi badal sakte.");
                        }
                    } else {
                        runtimeError(line, "'khali' ko number mein nahi badal sakte.");
                    }
                    break;
                }
                case OpCode::OP_TO_TEXT: {
                    Value val = pop(line);
                    stack_.emplace_back(valueToString(val));
                    break;
                }
                case OpCode::OP_POP: {
                    pop(line);
                    break;
                }
                case OpCode::OP_JUMP: {
                    if (instr.operand >= frames_.back().code->size()) {
                        runtimeError(line, "Invalid jump target.");
                    }
                    frames_.back().ip = instr.operand;
                    break;
                }
                case OpCode::OP_JUMP_IF_FALSE: {
                    Value cond = pop(line);
                    if (!isTruthy(cond)) {
                        if (instr.operand >= frames_.back().code->size()) {
                            runtimeError(line, "Invalid jump target.");
                        }
                        frames_.back().ip = instr.operand;
                    }
                    break;
                }
                case OpCode::OP_CALL: {
                    if (instr.operand >= chunk.functions.size()) {
                        runtimeError(line, "Invalid function index.");
                    }
                    if (frames_.size() >= kMaxCallDepth) {
                        runtimeError(line, "Stack overflow! Recursion bohot zyada gehra ho gaya (limit: " +
                                           std::to_string(kMaxCallDepth) + ").");
                    }
                    const FunctionInfo& fn = chunk.functions[instr.operand];
                    std::vector<Value> args(fn.arity);
                    for (size_t i = fn.arity; i > 0; --i) {
                        args[i - 1] = pop(line);
                    }
                    CallFrame newFrame;
                    newFrame.code = &fn.code;
                    newFrame.ip = 0;
                    newFrame.functionName = fn.name;
                    for (size_t i = 0; i < fn.arity; ++i) {
                        newFrame.locals[fn.params[i]] = std::move(args[i]);
                    }
                    frames_.push_back(std::move(newFrame));
                    break;
                }
                case OpCode::OP_RETURN: {
                    Value retVal = pop(line);
                    frames_.pop_back();
                    stack_.push_back(std::move(retVal));
                    break;
                }
                case OpCode::OP_BUILD_LIST: {
                    uint32_t count = instr.operand;
                    auto list = std::make_shared<ValueList>();
                    list->items.resize(count);
                    for (uint32_t i = count; i > 0; --i) {
                        list->items[i - 1] = pop(line);
                    }
                    stack_.emplace_back(std::move(list));
                    break;
                }
                case OpCode::OP_BUILD_DICT: {
                    uint32_t count = instr.operand;
                    auto dict = std::make_shared<ValueDict>();
                    std::vector<std::pair<std::string, Value>> pairs(count);
                    for (uint32_t i = count; i > 0; --i) {
                        Value val = pop(line);
                        Value key = pop(line);
                        pairs[i - 1] = {valueToString(key), std::move(val)};
                    }
                    for (auto& kv : pairs) {
                        dict->items[kv.first] = std::move(kv.second);
                    }
                    stack_.emplace_back(std::move(dict));
                    break;
                }
                case OpCode::OP_INDEX_GET: {
                    Value indexVal = pop(line);
                    Value target = pop(line);
                    if (std::holds_alternative<ListPtr>(target)) {
                        const auto& list = std::get<ListPtr>(target);
                        size_t idx = validateListIndex(indexVal, list->items.size(), line);
                        stack_.push_back(list->items[idx]);
                    } else if (std::holds_alternative<DictPtr>(target)) {
                        const auto& dict = std::get<DictPtr>(target);
                        std::string key = valueToString(indexVal);
                        auto it = dict->items.find(key);
                        if (it == dict->items.end()) {
                            runtimeError(line, "Dict mein key '" + key + "' nahi mili.");
                        }
                        stack_.push_back(it->second);
                    } else if (std::holds_alternative<std::string>(target)) {
                        const std::string& s = std::get<std::string>(target);
                        size_t idx = validateListIndex(indexVal, s.size(), line);
                        stack_.emplace_back(std::string(1, s[idx]));
                    } else {
                        runtimeError(line, "Index '[...]' sirf list, dict, ya text par laga sakte hain.");
                    }
                    break;
                }
                case OpCode::OP_INDEX_SET: {
                    Value val = pop(line);
                    Value indexVal = pop(line);
                    Value target = pop(line);
                    if (std::holds_alternative<ListPtr>(target)) {
                        const auto& list = std::get<ListPtr>(target);
                        size_t idx = validateListIndex(indexVal, list->items.size(), line);
                        list->items[idx] = std::move(val);
                    } else if (std::holds_alternative<DictPtr>(target)) {
                        const auto& dict = std::get<DictPtr>(target);
                        std::string key = valueToString(indexVal);
                        dict->items[key] = std::move(val);
                    } else {
                        runtimeError(line, "Index assignment 'obj[k] = val' sirf list ya dict par kaam karta hai.");
                    }
                    break;
                }
                case OpCode::OP_LEN: {
                    Value val = pop(line);
                    if (std::holds_alternative<ListPtr>(val)) {
                        const auto& list = std::get<ListPtr>(val);
                        stack_.emplace_back(static_cast<double>(list->items.size()));
                    } else if (std::holds_alternative<DictPtr>(val)) {
                        const auto& dict = std::get<DictPtr>(val);
                        stack_.emplace_back(static_cast<double>(dict->items.size()));
                    } else if (std::holds_alternative<std::string>(val)) {
                        stack_.emplace_back(static_cast<double>(std::get<std::string>(val).size()));
                    } else {
                        runtimeError(line, "'lambai(...)' sirf list, dict, ya text ke liye hai.");
                    }
                    break;
                }
                case OpCode::OP_APPEND: {
                    Value item = pop(line);
                    Value target = pop(line);
                    if (!std::holds_alternative<ListPtr>(target)) {
                        runtimeError(line, "'jodo(list, item)' ka pehla argument ek list hona chahiye.");
                    }
                    const auto& list = std::get<ListPtr>(target);
                    list->items.push_back(std::move(item));
                    stack_.push_back(target);
                    break;
                }
                case OpCode::OP_IMPORT: {
                    if (instr.operand >= chunk.constants.size() ||
                        !std::holds_alternative<std::string>(chunk.constants[instr.operand])) {
                        runtimeError(line, "Invalid module name constant.");
                    }
                    const std::string& modName = std::get<std::string>(chunk.constants[instr.operand]);
                    if (!StdLib::isValidModule(modName)) {
                        runtimeError(line, "Anjaan module '" + modName + "'.");
                    }
                    loadedModules_.insert(modName);
                    break;
                }
                case OpCode::OP_CALL_NATIVE: {
                    if (instr.operand >= chunk.constants.size() ||
                        !std::holds_alternative<std::string>(chunk.constants[instr.operand])) {
                        runtimeError(line, "Invalid native function name constant.");
                    }
                    const std::string& fnName = std::get<std::string>(chunk.constants[instr.operand]);
                    std::string modName = StdLib::getFunctionModule(fnName);
                    if (modName.empty() || loadedModules_.find(modName) == loadedModules_.end()) {
                        runtimeError(line, "Native function '" + fnName + "' ka module load nahi hua hai.");
                    }
                    int arity = StdLib::getFunctionArity(fnName);
                    std::vector<Value> args(static_cast<size_t>(arity));
                    for (int i = arity; i > 0; --i) {
                        args[static_cast<size_t>(i - 1)] = pop(line);
                    }
                    Value res = StdLib::callNative(fnName, args, line);
                    stack_.push_back(std::move(res));
                    break;
                }
                case OpCode::OP_TRY_BEGIN: {
                    if (instr.operand >= frames_.back().code->size()) {
                        runtimeError(line, "Invalid try-catch jump target.");
                    }
                    tryHandlers_.push_back(TryHandler{frames_.size(), instr.operand, stack_.size()});
                    break;
                }
                case OpCode::OP_TRY_END: {
                    if (!tryHandlers_.empty()) {
                        tryHandlers_.pop_back();
                    }
                    break;
                }
                case OpCode::OP_SLEEP: {
                    Value secVal = pop(line);
                    if (!std::holds_alternative<double>(secVal)) {
                        runtimeError(line, "'ruko(seconds)' ke liye number chahiye.");
                    }
                    double sec = std::get<double>(secVal);
                    if (sec > 0.0) {
                        std::this_thread::sleep_for(
                            std::chrono::duration<double>(sec));
                    }
                    stack_.emplace_back(nullptr);
                    break;
                }
                case OpCode::OP_CLEAR_SCREEN: {
#ifdef _WIN32
                    std::system("cls");
#else
                    std::cout << "\033[2J\033[H" << std::flush;
#endif
                    stack_.emplace_back(nullptr);
                    break;
                }
                case OpCode::OP_SORT_LIST: {
                    Value val = pop(line);
                    if (!std::holds_alternative<ListPtr>(val) || !std::get<ListPtr>(val)) {
                        runtimeError(line, "'sort_karo(list)' ke liye ek list chahiye.");
                    }
                    const auto& list = std::get<ListPtr>(val);
                    std::sort(list->items.begin(), list->items.end(),
                              [](const Value& a, const Value& b) {
                                  if (std::holds_alternative<double>(a) &&
                                      std::holds_alternative<double>(b)) {
                                      return std::get<double>(a) < std::get<double>(b);
                                  }
                                  return valueToString(a) < valueToString(b);
                              });
                    stack_.push_back(val);
                    break;
                }
                case OpCode::OP_HALT:
                    return;
                default:
                    runtimeError(line, "Anjaan bytecode instruction mili.");
            }
        } catch (const std::runtime_error& ex) {
            if (!tryHandlers_.empty() && tryHandlers_.back().frameDepth > stopDepth) {
                TryHandler h = tryHandlers_.back();
                tryHandlers_.pop_back();
                while (frames_.size() > h.frameDepth) {
                    frames_.pop_back();
                }
                if (stack_.size() > h.stackSize) {
                    stack_.resize(h.stackSize);
                }
                stack_.emplace_back(std::string(ex.what()));
                frames_.back().ip = h.catchIp;
            } else {
                throw;
            }
        }
    }
}

} // namespace naag
