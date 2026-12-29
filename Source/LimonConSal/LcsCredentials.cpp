#include "LcsCredentials.h"
#include <map>
#include <mutex>

#if defined (__APPLE__)
 #include <Security/Security.h>
#elif defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <wincred.h>
 #pragma comment (lib, "Advapi32.lib")
#endif

namespace rs::lcs::credentials
{

namespace
{
    const char* kService = "RENASOUND limon con sal";

#if defined (__APPLE__)
    CFStringRef cf (const std::string& s) { return CFStringCreateWithCString (kCFAllocatorDefault, s.c_str(), kCFStringEncodingUTF8); }

    CFMutableDictionaryRef query (const std::string& account)
    {
        auto q = CFDictionaryCreateMutable (kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFStringRef service = cf (kService), acc = cf (account);
        CFDictionarySetValue (q, kSecClass, kSecClassGenericPassword);
        CFDictionarySetValue (q, kSecAttrService, service);
        CFDictionarySetValue (q, kSecAttrAccount, acc);
        CFRelease (service); CFRelease (acc);
        return q;
    }
#elif defined (_WIN32)
    std::wstring target (const std::string& provider)
    {
        const std::string t = std::string (kService) + "/" + provider;
        const int n = MultiByteToWideChar (CP_UTF8, 0, t.c_str(), -1, nullptr, 0);
        std::wstring w ((size_t) (n > 0 ? n - 1 : 0), L'\0');
        if (n > 1) MultiByteToWideChar (CP_UTF8, 0, t.c_str(), -1, &w[0], n);
        return w;
    }
#else
    std::mutex memLock;
    std::map<std::string, std::string>& memory() { static std::map<std::string, std::string> m; return m; }
#endif
}

bool available()
{
#if defined (__APPLE__) || defined (_WIN32)
    return true;
#else
    return false;
#endif
}

const char* storeName()
{
#if defined (__APPLE__)
    return "the macOS Keychain";
#elif defined (_WIN32)
    return "Windows Credential Manager";
#else
    return "memory only (until RENASOUND quits)";
#endif
}

bool save (const std::string& provider, const std::string& secret, std::string& error)
{
#if defined (__APPLE__)
    auto q = query (provider);
    SecItemDelete (q);
    CFDataRef data = CFDataCreate (kCFAllocatorDefault, reinterpret_cast<const UInt8*> (secret.data()), (CFIndex) secret.size());
    CFDictionarySetValue (q, kSecValueData, data);
    CFDictionarySetValue (q, kSecAttrAccessible, kSecAttrAccessibleWhenUnlocked);
    const OSStatus st = SecItemAdd (q, nullptr);
    CFRelease (data); CFRelease (q);
    if (st != errSecSuccess) { error = "The Keychain refused it (error " + std::to_string ((int) st) + ")."; return false; }
    return true;
#elif defined (_WIN32)
    auto t = target (provider);
    CREDENTIALW c {};
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = &t[0];
    c.CredentialBlobSize = (DWORD) secret.size();
    c.CredentialBlob = (LPBYTE) const_cast<char*> (secret.data());
    c.Persist = CRED_PERSIST_LOCAL_MACHINE;
    if (! CredWriteW (&c, 0)) { error = "Credential Manager refused it (error " + std::to_string ((unsigned long) GetLastError()) + ")."; return false; }
    return true;
#else
    std::lock_guard<std::mutex> l (memLock);
    memory()[provider] = secret;
    error.clear();
    return true;
#endif
}

bool load (const std::string& provider, std::string& secret)
{
    secret.clear();
#if defined (__APPLE__)
    auto q = query (provider);
    CFDictionarySetValue (q, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue (q, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef result = nullptr;
    const OSStatus st = SecItemCopyMatching (q, &result);
    CFRelease (q);
    if (st != errSecSuccess || result == nullptr) return false;
    auto data = (CFDataRef) result;
    secret.assign (reinterpret_cast<const char*> (CFDataGetBytePtr (data)), (size_t) CFDataGetLength (data));
    CFRelease (result);
    return ! secret.empty();
#elif defined (_WIN32)
    auto t = target (provider);
    PCREDENTIALW c = nullptr;
    if (! CredReadW (t.c_str(), CRED_TYPE_GENERIC, 0, &c) || c == nullptr) return false;
    secret.assign (reinterpret_cast<const char*> (c->CredentialBlob), (size_t) c->CredentialBlobSize);
    CredFree (c);
    return ! secret.empty();
#else
    std::lock_guard<std::mutex> l (memLock);
    auto it = memory().find (provider);
    if (it == memory().end()) return false;
    secret = it->second;
    return true;
#endif
}

bool remove (const std::string& provider)
{
#if defined (__APPLE__)
    auto q = query (provider);
    const OSStatus st = SecItemDelete (q);
    CFRelease (q);
    return st == errSecSuccess || st == errSecItemNotFound;
#elif defined (_WIN32)
    auto t = target (provider);
    return CredDeleteW (t.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND;
#else
    std::lock_guard<std::mutex> l (memLock);
    memory().erase (provider);
    return true;
#endif
}

}
