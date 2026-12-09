#pragma once
#include <juce_core/juce_core.h>
#include <string>

/** Keeps small secrets (the TONE3000 login tokens) for the current OS user.
    Windows: encrypted with DPAPI, bound to the user account.
    macOS / Linux: stored as-is, in a file only the user can read or write (0600, in a 0700 folder);
    the Keychain isn't used because a plug-in's access to it depends on the host that loads it. */
namespace SecureStore
{
    std::string protect   (const std::string& plain);
    std::string unprotect (const std::string& stored);   // empty on failure

    /** Replaces `file` with `data` atomically; on macOS / Linux the file is readable by its owner only. */
    bool writePrivateFile (const juce::File& file, const std::string& data);
}
