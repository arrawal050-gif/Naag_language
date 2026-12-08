#pragma once

#include "bytecode.hpp"

#include <atomic>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace naag {

using FunctionInvoker = std::function<Value(const std::string& fnName,
                                            const std::vector<Value>& args,
                                            int line)>;
using TaskSpawner = std::function<Value(const std::string& fnName,
                                        const std::vector<Value>& args,
                                        int line,
                                        const std::atomic<bool>* cancelFlag)>;

class StdLib {
public:
    static void setFunctionInvoker(FunctionInvoker invoker);
    static void setTaskSpawner(TaskSpawner spawner);
    static void setScriptDir(const std::string& dir);
    static const std::string& getScriptDir();
    static bool isValidModule(const std::string& moduleName);
    static const std::unordered_map<std::string, int>& getModuleFunctions(const std::string& moduleName);
    static int getFunctionArity(const std::string& fnName);
    static std::string getFunctionModule(const std::string& fnName);
    static Value callNative(const std::string& fnName, const std::vector<Value>& args, int line);
};

} // namespace naag
