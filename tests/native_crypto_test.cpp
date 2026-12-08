#include "native_crypto.hpp"
#include "native_registry.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace fs = std::filesystem;

int main() {
    using namespace naag::crypto;
    using namespace naag::registry;

    // 1. Native SHA-256 NIST vector ("abc")
    const char* abc = "abc";
    std::string h = sha256Bytes(reinterpret_cast<const uint8_t*>(abc), 3);
    assert(h == "sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    // 2. Canonical payload exact format
    std::string payload = canonicalSigningPayload("demo", "1.0.0", h, "alice", "ed25519-0123456789abcdef");
    assert(payload == "{\"algorithm\":\"Ed25519\",\"archive_sha256\":\"sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\",\"key_id\":\"ed25519-0123456789abcdef\",\"name\":\"demo\",\"publisher\":\"alice\",\"version\":\"1.0.0\"}");

    // 3. Temp dir for keygen, pack, sign, verify, tamper, revoke
    fs::path tmp = fs::temp_directory_path() / "naag_m52_native_crypto_test";
    fs::remove_all(tmp);
    fs::create_directories(tmp / "pkg" / "src");
    {
        std::ofstream m(tmp / "pkg" / "naag-package.json");
        m << "{\"name\":\"demo\",\"version\":\"1.0.0\",\"entry\":\"src/main.ng\"}\n";
        std::ofstream s(tmp / "pkg" / "src" / "main.ng");
        s << "shuru\n    dikhao \"hello\"\nkhatam\n";
    }

    auto kp = generateEd25519Keypair("alice", (tmp / "keys").string());
    assert(!kp.keyId.empty() && kp.keyId.rfind("ed25519-", 0) == 0);
    assert(fs::exists(kp.privateKeyPath) && fs::exists(kp.publicKeyPath));

    fs::path ngpkg = tmp / "demo.ngpkg";
    auto packed = packPackage((tmp / "pkg").string(), ngpkg.string());
    assert(packed.name == "demo" && packed.version == "1.0.0" && packed.fileCount == 2);

    fs::path sigFile = tmp / "demo.sig.json";
    auto sig = signArchive(ngpkg.string(), kp.privateKeyPath, "alice", kp.keyId, sigFile.string());
    assert(sig.algorithm == "Ed25519");

    std::string sigJson;
    {
        std::ifstream sf(sigFile, std::ios::binary);
        sigJson.assign((std::istreambuf_iterator<char>(sf)), std::istreambuf_iterator<char>());
    }

    std::string keyringValid = "{\"keys\":{\"" + kp.keyId + "\":{\"publisher\":\"alice\",\"public_key_pem\":\"" +
                               jsonEscape(kp.publicKeyPem) + "\"}},\"revoked_keys\":[]}";
    auto vr = verifyArchiveFromJsonStrings(ngpkg.string(), sigJson, keyringValid);
    assert(vr.verified && vr.name == "demo" && vr.version == "1.0.0" && vr.keyId == kp.keyId);

    // 4. Reject revoked key
    std::string keyringRevoked = "{\"keys\":{\"" + kp.keyId + "\":{\"publisher\":\"alice\",\"public_key_pem\":\"" +
                                 jsonEscape(kp.publicKeyPem) + "\"}},\"revoked_keys\":[\"" + kp.keyId + "\"]}";
    bool threwRevoked = false;
    try {
        verifyArchiveFromJsonStrings(ngpkg.string(), sigJson, keyringRevoked);
    } catch (const std::exception&) {
        threwRevoked = true;
    }
    assert(threwRevoked);

    // 5. Reject invalid signature
    std::string badSigJson = sigJson;
    auto pos = badSigJson.find("\"signature\": \"");
    assert(pos != std::string::npos);
    badSigJson[pos + 15] = (badSigJson[pos + 15] == 'A') ? 'B' : 'A';
    bool threwBadSig = false;
    try {
        verifyArchiveFromJsonStrings(ngpkg.string(), badSigJson, keyringValid);
    } catch (const std::exception&) {
        threwBadSig = true;
    }
    assert(threwBadSig);

    // 6. Reject tampered archive
    {
        std::ofstream tf(ngpkg, std::ios::binary | std::ios::app);
        tf << "tamper";
    }
    bool threwTamper = false;
    try {
        verifyArchiveFromJsonStrings(ngpkg.string(), sigJson, keyringValid);
    } catch (const std::exception&) {
        threwTamper = true;
    }
    assert(threwTamper);

    // 7. Reject insecure HTTP for non-localhost
    bool threwHttp = false;
#ifdef _WIN32
    _putenv_s("NAAG_REGISTRY_URL", "http://example.com");
    _putenv_s("NAAG_REGISTRY_ALLOW_HTTP", "0");
#else
    setenv("NAAG_REGISTRY_URL", "http://example.com", 1);
    setenv("NAAG_REGISTRY_ALLOW_HTTP", "0", 1);
#endif
    try {
        getRegistryUrl();
    } catch (const std::exception&) {
        threwHttp = true;
    }
    assert(threwHttp);

    // 8. Safe archive member check
    assert(isSafeArchiveMember("src/main.ng"));
    assert(!isSafeArchiveMember("../evil.ng"));
    assert(!isSafeArchiveMember("/etc/passwd"));
    assert(!isSafeArchiveMember("a\\b.ng"));

    fs::remove_all(tmp);
    std::cout << "NATIVE_CRYPTO_UNIT_TESTS_OK\n";
    return 0;
}
