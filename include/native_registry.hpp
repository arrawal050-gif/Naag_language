#pragma once

#include <string>
#include <vector>

namespace naag {
namespace registry {

struct HttpResponse {
    int statusCode = 0;
    std::string body;
};

// URL validation & transport
std::string getRegistryUrl();
HttpResponse httpRequest(const std::string& method,
                         const std::string& url,
                         const std::string& jsonBody = "",
                         const std::string& bearerToken = "");

// OS Credential Storage (Windows Credential Manager / protected file + env override)
std::string loadAuthToken(const std::string& registryUrl);
void saveAuthToken(const std::string& registryUrl, const std::string& token);

// Native `nvm pkg` registry commands (zero Python dependency)
int cmdLogin(const std::vector<std::string>& args);
int cmdLogout();
int cmdSearch(const std::string& query);
int cmdInfo(const std::string& name);
int cmdInstallRemote(const std::string& projectDir, const std::string& spec);
int cmdPublish(const std::string& projectDir, const std::vector<std::string>& extraArgs);
int cmdOwner(const std::vector<std::string>& args);

} // namespace registry
} // namespace naag
