#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace naag {
namespace crypto {

struct PackResult {
    std::string name;
    std::string version;
    std::string archiveSha256;
    std::string dirSha256;
    size_t fileCount = 0;
};

struct KeygenResult {
    std::string publisher;
    std::string keyId;
    std::string privateKeyPath;
    std::string publicKeyPath;
    std::string publicKeyPem;
};

struct SignatureDoc {
    std::string name;
    std::string version;
    std::string archiveSha256;
    std::string publisher;
    std::string keyId;
    std::string algorithm = "Ed25519";
    std::string signatureB64;
};

struct VerifyResult {
    bool verified = false;
    std::string name;
    std::string version;
    std::string keyId;
};

// Base64 helpers
std::string base64Encode(const uint8_t* data, size_t len);
std::vector<uint8_t> base64Decode(const std::string& b64);

// SHA-256 (returns lowercase 64-char hex or "sha256:<hex>")
std::string sha256Hex(const uint8_t* data, size_t len);
std::string sha256Bytes(const uint8_t* data, size_t len);
std::string sha256File(const std::string& path);
std::string sha256Dir(const std::string& pkgDir);

// Ed25519 keys, canonical payload, signing & verification
KeygenResult generateEd25519Keypair(const std::string& publisherId, const std::string& outDir);
std::vector<uint8_t> decodeEd25519PrivateSeedPem(const std::string& pem);
std::vector<uint8_t> decodeEd25519PublicKeyPem(const std::string& pem);
std::string computeKeyIdFromPublicPem(const std::string& pubPem);

std::string canonicalSigningPayload(const std::string& name,
                                    const std::string& version,
                                    const std::string& archiveSha256,
                                    const std::string& publisher,
                                    const std::string& keyId);

SignatureDoc signArchive(const std::string& ngpkgPath,
                         const std::string& privKeyPath,
                         const std::string& publisher,
                         const std::string& keyId,
                         const std::string& outSigPath = "");

VerifyResult verifyArchiveFromJsonStrings(const std::string& ngpkgPath,
                                          const std::string& sigJson,
                                          const std::string& keyringJson);

// Archive packing/unpacking (.ngpkg ZIP/DEFLATE via miniz)
bool isSafeArchiveMember(const std::string& name);
PackResult packPackage(const std::string& pkgDir, const std::string& outNgpkg);
void unpackPackage(const std::string& ngpkgPath, const std::string& destDir);

// JSON helpers
std::string jsonEscape(const std::string& s);

} // namespace crypto
} // namespace naag
