#include "SecureStore.h"

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
 #include <dpapi.h>

namespace
{
    std::string transform (const std::string& in, bool encrypt)
    {
        DATA_BLOB input  { (DWORD) in.size(), (BYTE*) in.data() };
        DATA_BLOB output {};

        const BOOL ok = encrypt ? CryptProtectData   (&input, L"AtiNAMatiC Random", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)
                                : CryptUnprotectData (&input, nullptr,         nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output);
        if (! ok)
            return {};

        std::string result ((const char*) output.pbData, output.cbData);
        SecureZeroMemory (output.pbData, output.cbData);
        LocalFree (output.pbData);
        return result;
    }
}

std::string SecureStore::protect   (const std::string& plain)  { return transform (plain,  true); }
std::string SecureStore::unprotect (const std::string& stored) { return transform (stored, false); }

bool SecureStore::writePrivateFile (const juce::File& file, const std::string& data)
{
    if (file.getParentDirectory().createDirectory().failed())
        return false;

    juce::TemporaryFile temp (file);
    return temp.getFile().replaceWithData (data.data(), data.size()) && temp.overwriteTargetFileWithTemporary();
}

#else
 #include <cerrno>
 #include <cstdio>
 #include <fcntl.h>
 #include <sys/stat.h>
 #include <unistd.h>

std::string SecureStore::protect   (const std::string& plain)  { return plain; }
std::string SecureStore::unprotect (const std::string& stored) { return stored; }

bool SecureStore::writePrivateFile (const juce::File& file, const std::string& data)
{
    const auto folder = file.getParentDirectory();
    if (folder.createDirectory().failed())
        return false;
    ::chmod (folder.getFullPathName().toRawUTF8(), 0700);

    // Write a private temporary file next to the target, then rename it over the target.
    const auto tempPath = file.getFullPathName() + ".tmp" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt());
    const int fd = ::open (tempPath.toRawUTF8(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0)
        return false;

    bool ok = ::fchmod (fd, 0600) == 0;
    for (size_t done = 0; ok && done < data.size();)
    {
        const auto n = ::write (fd, data.data() + done, data.size() - done);
        if (n < 0 && errno == EINTR)
            continue;
        ok = n > 0;
        done += ok ? (size_t) n : 0;
    }
    ok = ::close (fd) == 0 && ok;
    ok = ok && std::rename (tempPath.toRawUTF8(), file.getFullPathName().toRawUTF8()) == 0;
    if (! ok)
        ::unlink (tempPath.toRawUTF8());
    return ok;
}

#endif
