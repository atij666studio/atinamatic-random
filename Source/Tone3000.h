// =============================================================================
//  Tone3000.h — minimal TONE3000 v1 API client for Online Random
//  (https://www.tone3000.com/api). Adapted from AtiNAMatiC-Tone's
//  Tone3000Client, reshaped for a plugin:
//
//    - search / listModels / download are BLOCKING and meant for a worker
//      thread (OnlineRoller), so nothing outlives the processor.
//    - Sign-in is OAuth 2.0 + PKCE: the system browser opens the authorize
//      page, a one-shot loopback server on 127.0.0.1:53017 receives the code,
//      and tokens are stored in <UserAppData>/AtiNAMatiC-Random/tone3000.json.
//    - Every instance reads the same file; a refresh first re-reads it, so two
//      instances never fight over a rotated refresh token.
// =============================================================================
#pragma once
#include <juce_core/juce_core.h>
#include <juce_cryptography/juce_cryptography.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <atomic>
#include "SecureStore.h"

class Tone3000
{
public:
    struct Tone  { int id = 0; juce::String title, format, user; };
    struct Model { int id = 0; juce::String name, url; };

    // This app's own publishable key (a client_id: public by design, safe to
    // ship). Its redirect URI must be registered as redirectUri() below.
    static juce::String clientId()     { return "t3k_pub_Dp6sIrii6ybPClRBMjZpZpfQIBwA5mxL"; }
    static constexpr int kLoopbackPort = 53017;
    static juce::String redirectUri()  { return "http://localhost:53017/callback"; }

    Tone3000()  { const juce::ScopedLock sl (lock_); load(); }
    ~Tone3000() { stopLoopback(); }

    bool isSignedIn() const       { const juce::ScopedLock sl (lock_); return account_.accessToken.isNotEmpty(); }
    juce::String username() const { const juce::ScopedLock sl (lock_); return account_.username; }
    bool isSigningIn() const noexcept { return loopbackRunning_.load(); }

    void signOut()
    {
        const juce::ScopedLock sl (lock_);
        account_ = {};
        credentialsFile().deleteFile();
        legacyCredentialsFile().deleteFile();
    }

    /** Opens the browser; done(ok, message) arrives on the message thread. */
    void signIn (std::function<void (bool, juce::String)> done)
    {
        stopLoopback();
        onSignedIn_ = std::move (done);
        verifier_ = randomBase64Url (64);
        state_    = randomBase64Url (24);

        loopbackSocket_ = std::make_unique<juce::StreamingSocket>();
        if (! loopbackSocket_->createListener (kLoopbackPort, "127.0.0.1"))
        {
            loopbackSocket_.reset();
            finishSignIn (false, "Port " + juce::String (kLoopbackPort) + " is busy (another app signing in?)");
            return;
        }
        loopbackRunning_ = true;
        loopbackThread_ = std::make_unique<LoopbackThread> (*this);
        loopbackThread_->startThread();

        const juce::SHA256 sha (verifier_.toRawUTF8(), (size_t) verifier_.getNumBytesAsUTF8());
        const auto digest = sha.getRawData();
        juce::URL u ("https://www.tone3000.com/api/v1/oauth/authorize");
        u = u.withParameter ("client_id",             clientId())
             .withParameter ("redirect_uri",          redirectUri())
             .withParameter ("response_type",         "code")
             .withParameter ("code_challenge",        base64Url (digest.getData(), digest.getSize()))
             .withParameter ("code_challenge_method", "S256")
             .withParameter ("state",                 state_);
        if (! u.launchInDefaultBrowser())
            finishSignIn (false, "Could not open the web browser.");
    }

    //==========================================================================
    //  Blocking calls — worker thread only.
    //==========================================================================
    /** gear: "amp", "amp-cab", "cab" or empty; format: "nam", "ir", ...;
        architecture: "2" (A2) or empty (A1 + custom). */
    bool search (const juce::String& query, const juce::String& gear, const juce::String& format,
                 const juce::String& architecture, const juce::String& sort, int page,
                 juce::Array<Tone>& out, int& totalPages, juce::String& error)
    {
        juce::URL u ("https://www.tone3000.com/api/v1/tones/search");
        u = u.withParameter ("query", query)
             .withParameter ("page", juce::String (page))
             .withParameter ("page_size", "25")
             .withParameter ("sort", sort);
        if (gear.isNotEmpty())         u = u.withParameter ("gears", gear);
        if (format.isNotEmpty())       u = u.withParameter ("format", format);
        if (architecture.isNotEmpty()) u = u.withParameter ("architecture", architecture);

        juce::var v;
        if (! getJson (u, v, error)) return false;
        totalPages = juce::jmax (1, (int) v.getProperty ("total_pages", 1));
        if (auto* arr = v.getProperty ("data", {}).getArray())
            for (const auto& t : *arr)
            {
                Tone tone;
                tone.id     = (int) t.getProperty ("id", 0);
                tone.title  = t.getProperty ("title", "").toString();
                tone.format = t.getProperty ("format", t.getProperty ("platform", "")).toString();
                tone.user   = t.getProperty ("user", {}).getProperty ("username", "").toString();
                if (tone.id > 0) out.add (tone);
            }
        return true;
    }

    bool listModels (int toneId, const juce::String& architecture, juce::Array<Model>& out, juce::String& error)
    {
        juce::URL u ("https://www.tone3000.com/api/v1/models");
        u = u.withParameter ("tone_id", juce::String (toneId)).withParameter ("page_size", "100");
        if (architecture.isNotEmpty()) u = u.withParameter ("architecture", architecture);

        juce::var v;
        if (! getJson (u, v, error)) return false;
        if (auto* arr = v.getProperty ("data", {}).getArray())
            for (const auto& m : *arr)
            {
                Model model;
                model.id   = (int) m.getProperty ("id", 0);
                model.name = m.getProperty ("name", "").toString();
                model.url  = m.getProperty ("model_url", "").toString();
                if (model.url.isNotEmpty()) out.add (model);
            }
        return true;
    }

    bool download (const juce::String& url, const juce::File& dest, juce::String& error)
    {
        int status = 0;
        auto in = open (juce::URL (url), status, 30000, error);
        if (in == nullptr) return false;
        if (status < 200 || status >= 300) { error = "download failed (HTTP " + juce::String (status) + ")"; return false; }

        const auto tmp = dest.getSiblingFile (dest.getFileName() + ".part");
        dest.getParentDirectory().createDirectory();
        {
            juce::FileOutputStream fos (tmp);
            if (! fos.openedOk() || fos.writeFromInputStream (*in, -1) <= 0)
            {
                error = "could not save " + dest.getFileName();
                tmp.deleteFile();
                return false;
            }
        }
        return tmp.moveFileTo (dest);
    }

private:
    struct Account { juce::String accessToken, refreshToken, username; juce::Time expiry; };

    static juce::File dataFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("AtiNAMatiC-Random");
    }
    /** The sign-in, protected by SecureStore (DPAPI on Windows; owner-only file on macOS / Linux). */
    static juce::File credentialsFile()       { return dataFolder().getChildFile ("tone3000.session"); }
    /** 1.0.0 kept the tokens here as plain JSON; read once, then replaced by the protected file. */
    static juce::File legacyCredentialsFile() { return dataFolder().getChildFile ("tone3000.json"); }

    // ----- token store (call with lock_ held) -----
    void load()
    {
        juce::var v;
        juce::MemoryBlock stored;
        if (credentialsFile().loadFileAsData (stored))
        {
            const auto plain = SecureStore::unprotect ({ (const char*) stored.getData(), stored.getSize() });
            v = juce::JSON::parse (juce::String::fromUTF8 (plain.data(), (int) plain.size()));
        }
        bool migrate = false;
        if (! v.isObject() && legacyCredentialsFile().existsAsFile())
        {
            v = juce::JSON::parse (legacyCredentialsFile());
            migrate = true;
        }
        if (! v.isObject()) return;
        account_.accessToken  = v.getProperty ("accessToken", "").toString();
        account_.refreshToken = v.getProperty ("refreshToken", "").toString();
        account_.username     = v.getProperty ("username", "").toString();
        account_.expiry       = juce::Time ((juce::int64) (double) v.getProperty ("expiry", 0.0));
        if (migrate)
        {
            save();
            if (credentialsFile().existsAsFile()) legacyCredentialsFile().deleteFile();
        }
    }

    void save() const
    {
        juce::DynamicObject::Ptr o (new juce::DynamicObject());
        o->setProperty ("accessToken",  account_.accessToken);
        o->setProperty ("refreshToken", account_.refreshToken);
        o->setProperty ("username",     account_.username);
        o->setProperty ("expiry",       (double) account_.expiry.toMilliseconds());
        const auto stored = SecureStore::protect (juce::JSON::toString (juce::var (o.get())).toStdString());
        if (! stored.empty())
            SecureStore::writePrivateFile (credentialsFile(), stored);
    }

    /** A valid access token, refreshed if it is about to expire; empty if signed out. */
    juce::String accessToken()
    {
        const juce::ScopedLock sl (lock_);
        if (account_.expiry > juce::Time::getCurrentTime() + juce::RelativeTime::seconds (60))
            return account_.accessToken;
        load();   // another instance may have refreshed already
        if (account_.expiry <= juce::Time::getCurrentTime() + juce::RelativeTime::seconds (60)
              && account_.refreshToken.isNotEmpty())
            postToken ("grant_type=refresh_token&refresh_token=" + juce::URL::addEscapeChars (account_.refreshToken, true)
                       + "&client_id=" + clientId());
        return account_.accessToken;
    }

    /** POSTs to /oauth/token and stores the tokens (lock_ held). */
    bool postToken (const juce::String& form)
    {
        int status = 0;
        const auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                              .withConnectionTimeoutMs (15000).withStatusCode (&status)
                              .withExtraHeaders ("Content-Type: application/x-www-form-urlencoded\r\nUser-Agent: AtiNAMatiC-Random\r\n")
                              .withHttpRequestCmd ("POST");
        auto in = juce::URL ("https://www.tone3000.com/api/v1/oauth/token").withPOSTData (form).createInputStream (opts);
        if (in == nullptr) return false;
        const auto v = juce::JSON::parse (in->readEntireStreamAsString());
        const auto at = v.getProperty ("access_token", "").toString();
        if (status < 200 || status >= 300 || at.isEmpty()) return false;
        account_.accessToken = at;
        if (const auto rt = v.getProperty ("refresh_token", "").toString(); rt.isNotEmpty()) account_.refreshToken = rt;
        account_.expiry = juce::Time::getCurrentTime() + juce::RelativeTime::seconds ((int) v.getProperty ("expires_in", 3600));
        save();
        return true;
    }

    /** The access token only ever goes to TONE3000 itself, over https: never to a model_url on
        another host (e.g. signed storage URLs), and never in the clear. */
    static bool mayCarryToken (const juce::URL& u)
    {
        const auto host = u.getDomain().toLowerCase();
        return u.getScheme() == "https" && (host == "tone3000.com" || host.endsWith (".tone3000.com"));
    }

    std::unique_ptr<juce::InputStream> open (const juce::URL& u, int& status, int timeoutMs, juce::String& error)
    {
        const auto token = accessToken();
        if (token.isEmpty()) { error = "not signed in to TONE3000"; return {}; }
        if (u.getScheme() != "https") { error = "refused a non-https TONE3000 link"; return {}; }
        const auto auth = mayCarryToken (u) ? "Authorization: Bearer " + token + "\r\n" : juce::String();
        const auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                              .withConnectionTimeoutMs (timeoutMs).withStatusCode (&status)
                              .withExtraHeaders (auth + "User-Agent: AtiNAMatiC-Random\r\n")
                              .withHttpRequestCmd ("GET");
        auto in = u.createInputStream (opts);
        if (in == nullptr) error = "no connection to TONE3000";
        return in;
    }

    bool getJson (const juce::URL& u, juce::var& v, juce::String& error)
    {
        int status = 0;
        auto in = open (u, status, 15000, error);
        if (in == nullptr) return false;
        v = juce::JSON::parse (in->readEntireStreamAsString());
        if (status >= 200 && status < 300) return true;
        const auto msg = v.getProperty ("error_description", v.getProperty ("message", v.getProperty ("error", ""))).toString();
        error = status == 429 ? juce::String ("TONE3000 rate limit hit, try again in a minute")
              : status == 401 ? juce::String ("TONE3000 sign-in expired, please sign in again")
              : "TONE3000 error " + juce::String (status) + (msg.isNotEmpty() ? ": " + msg : juce::String());
        return false;
    }

    //==========================================================================
    //  OAuth loopback
    //==========================================================================
    struct LoopbackThread : juce::Thread
    {
        explicit LoopbackThread (Tone3000& o) : juce::Thread ("TONE3000 sign-in"), owner (o) {}
        void run() override { owner.serveCallback(); }
        Tone3000& owner;
    };

    void serveCallback()
    {
        while (loopbackRunning_.load())
        {
            std::unique_ptr<juce::StreamingSocket> conn (loopbackSocket_->waitForNextConnection());
            if (conn == nullptr || ! loopbackRunning_.load()) return;

            char buf[8192];
            const int n = conn->read (buf, (int) sizeof (buf) - 1, true);
            const juce::String req (juce::CharPointer_UTF8 (buf), (size_t) juce::jmax (0, n));
            const auto path = req.upToFirstOccurrenceOf ("\r\n", false, false)
                                 .fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
            if (! path.startsWith ("/callback")) { reply (*conn, true, {}, false); continue; }   // favicon etc.

            juce::String code, state, err;
            for (const auto& kv : juce::StringArray::fromTokens (path.fromFirstOccurrenceOf ("?", false, false), "&", ""))
            {
                const auto k = kv.upToFirstOccurrenceOf ("=", false, false);
                const auto v = juce::URL::removeEscapeChars (kv.fromFirstOccurrenceOf ("=", false, false).replace ("+", " "));
                if (k == "code") code = v; else if (k == "state") state = v;
                else if (k == "error" || k == "error_description") err = err.isEmpty() ? v : err + ": " + v;
            }

            bool ok = false;
            if (err.isEmpty() && state != state_) err = "Sign-in state mismatch, please try again.";
            else if (err.isEmpty() && code.isEmpty()) err = "No authorization code received.";
            if (err.isEmpty())
            {
                const juce::ScopedLock sl (lock_);
                ok = postToken ("grant_type=authorization_code&code=" + juce::URL::addEscapeChars (code, true)
                                + "&code_verifier=" + juce::URL::addEscapeChars (verifier_, true)
                                + "&redirect_uri=" + juce::URL::addEscapeChars (redirectUri(), true)
                                + "&client_id=" + clientId());
                if (! ok) err = "Token exchange failed.";
            }
            if (ok) fetchUsername();
            reply (*conn, false, err, ok);
            loopbackRunning_ = false;
            juce::MessageManager::callAsync ([weak = juce::WeakReference<Tone3000> (this), ok, err]
            {
                if (auto* self = weak.get()) { self->stopLoopback(); self->finishSignIn (ok, err); }
            });
            return;
        }
    }

    void fetchUsername()
    {
        juce::var v; juce::String e;
        if (getJson (juce::URL ("https://www.tone3000.com/api/v1/user"), v, e))
        {
            const juce::ScopedLock sl (lock_);
            account_.username = v.getProperty ("username", "").toString();
            save();
        }
    }

    static void reply (juce::StreamingSocket& conn, bool noise, const juce::String& err, bool ok)
    {
        const juce::String body = noise ? juce::String ("<!doctype html><html></html>")
            : "<!doctype html><html><head><meta charset=\"utf-8\"><title>AtiNAMatiC Random</title></head>"
              "<body style=\"background:#14111c;color:#eee;font-family:sans-serif;text-align:center;padding-top:15vh\">"
              "<h2>" + juce::String (ok ? "Signed in to TONE3000" : "Sign-in failed") + "</h2><p>"
              + (ok ? juce::String ("You can close this tab and go back to AtiNAMatiC Random.")
                    : err.replace ("&", "&amp;").replace ("<", "&lt;")) + "</p></body></html>";
        juce::String resp;
        resp << "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: "
             << (int) body.getNumBytesAsUTF8() << "\r\nConnection: close\r\n\r\n" << body;
        conn.write (resp.toRawUTF8(), (int) resp.getNumBytesAsUTF8());
        conn.close();
    }

    void stopLoopback()
    {
        loopbackRunning_ = false;
        if (loopbackSocket_ != nullptr) loopbackSocket_->close();
        if (loopbackThread_ != nullptr) loopbackThread_->stopThread (2000);
        loopbackThread_.reset();
        loopbackSocket_.reset();
    }

    void finishSignIn (bool ok, const juce::String& message)
    {
        if (auto cb = std::exchange (onSignedIn_, nullptr)) cb (ok, message);
    }

    static juce::String base64Url (const void* data, size_t size)
    {
        auto s = juce::Base64::toBase64 (data, size).replaceCharacter ('+', '-').replaceCharacter ('/', '_');
        while (s.endsWithChar ('=')) s = s.dropLastCharacters (1);
        return s;
    }

    static juce::String randomBase64Url (int numBytes)
    {
        juce::MemoryBlock mb ((size_t) numBytes);
        juce::Random r;
        r.setSeedRandomly();
        for (int i = 0; i < numBytes; ++i) static_cast<juce::uint8*> (mb.getData())[i] = (juce::uint8) r.nextInt (256);
        return base64Url (mb.getData(), mb.getSize());
    }

    mutable juce::CriticalSection lock_;
    Account account_;
    juce::String verifier_, state_;
    std::function<void (bool, juce::String)> onSignedIn_;
    std::unique_ptr<juce::StreamingSocket> loopbackSocket_;
    std::unique_ptr<juce::Thread> loopbackThread_;
    std::atomic<bool> loopbackRunning_ { false };

    JUCE_DECLARE_WEAK_REFERENCEABLE (Tone3000)
    JUCE_DECLARE_NON_COPYABLE (Tone3000)
};
