#pragma once
#include <string>

// =============================================================================
//  limón con sal. — API keys in the operating system's own credential store
//
//  macOS: the Keychain (a generic password, service "RENASOUND limon con sal").
//  Windows: Credential Manager (a generic credential, "RENASOUND limon con sal/<provider>").
//  Elsewhere there's no store RENASOUND uses: a key lives only in memory until
//  RENASOUND quits. Keys never go into a project, a settings file or the source.
//  (No JUCE here, so the system headers stay out of the rest of RENASOUND.)
// =============================================================================
namespace rs::lcs::credentials
{
bool available();
const char* storeName();
bool save (const std::string& provider, const std::string& secret, std::string& error);
bool load (const std::string& provider, std::string& secret);
bool remove (const std::string& provider);
}
