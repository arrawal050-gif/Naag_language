#pragma once

#include <map>
#include <string>
#include <vector>

namespace naag {

struct ProjectManifest {
    std::string name;
    std::string version = "1.0.0";
    std::string description;
    std::string author;
    std::string entry = "src/main.ng";
    std::string naagVersion = ">=1.0.0";
    std::map<std::string, std::string> dependencies;
    std::map<std::string, std::string> devDependencies;
    std::map<std::string, std::string> metadata;
};

struct PackageManifest {
    std::string name;
    std::string version = "1.0.0";
    std::string description;
    std::string author;
    std::string license = "MIT";
    std::string entry = "src/main.ng";
    std::string minNaagVersion = "1.0.0";
    std::map<std::string, std::string> dependencies;
};

struct LockEntry {
    std::string name;
    std::string version;
    std::string source;
    std::string entry = "src/main.ng";
    std::string integrity;
};

bool isValidPackageName(const std::string& name);
bool isValidSemver(const std::string& ver);
bool isSafeRelativePath(const std::string& rel);

ProjectManifest loadProjectManifest(const std::string& projectDir);
void saveProjectManifest(const std::string& projectDir, const ProjectManifest& m);

PackageManifest loadPackageManifest(const std::string& pkgDir);
void savePackageManifest(const std::string& pkgDir, const PackageManifest& m);

int initProject(const std::string& targetDir, const std::string& name);
int cleanProject(const std::string& projectDir);

// Milestone 2: Package manager commands
int pkgInit(const std::string& targetDir, const std::string& name);
int pkgAdd(const std::string& projectDir, const std::string& spec, bool dev = false);
int pkgRemove(const std::string& projectDir, const std::string& name);
int pkgInstall(const std::string& projectDir);
int pkgList(const std::string& projectDir);
int pkgVerify(const std::string& projectDir);

// Phase 4.1: Public / Local Registry commands
int pkgSearch(const std::string& query);
int pkgInfo(const std::string& name);
int pkgInstallRemote(const std::string& projectDir, const std::string& spec);
int pkgPublish(const std::string& projectDir, const std::vector<std::string>& extraArgs);
int pkgOwner(const std::vector<std::string>& args);
int pkgLogin(const std::vector<std::string>& args);
int pkgLogout();

// Resolve an installed package's entry .ng file path (empty string if not found)
std::string resolveInstalledPackageEntry(const std::string& startDir, const std::string& pkgName);

} // namespace naag
