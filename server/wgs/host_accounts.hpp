#pragma once

// Host accounts for the standalone WGS host. Worldgroup owns User-IDs and passwords and hands an authenticated
// account to the game module; this store plays that part. Passwords are kept as salted PBKDF2-HMAC-SHA256 hashes.

#include "host_menu.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace wccmmud::host
{
struct Account
{
        // As the caller typed it at signup.
        std::string userId;
        // The GenderOption key chosen at signup.
        std::string gender;
        std::string salt;
        std::uint32_t iterations = 0;
        std::string hash;
        std::string created;
};

// The lookup key for a User-ID: ASCII lowercase, as the game module keys its accounts.
std::string accountKey(const std::string &userId);

// Empty when the User-ID meets the configured rules, otherwise the reason it does not. "NEW" is reserved.
std::string checkUsername(const ServerConfig &config, const std::string &userId);

// A one-line description of the User-ID rules for the signup prompt.
std::string describeUsernameRules(const ServerConfig &config);

class AccountStore
{
    public:
        // Reads the accounts file if it exists. Throws std::runtime_error naming the file and line on a bad record.
        explicit AccountStore(std::filesystem::path path);

        const Account *find(const std::string &userId) const;
        bool verify(const std::string &userId, const std::string &password) const;
        // Adds the account and rewrites the file. Returns false when the User-ID is already taken.
        bool create(const std::string &userId, const std::string &password, const std::string &gender);

        const std::filesystem::path &path() const
        {
            return path_;
        }

    private:
        std::filesystem::path path_;
        std::vector<Account> accounts_;

        void save() const;
};

// PBKDF2-HMAC-SHA256 (RFC 8018, one 32-byte block) over the password and salt, as lowercase hex.
std::string passwordHash(const std::string &password, const std::string &salt, std::uint32_t iterations);
std::string sha256Hex(const std::string &bytes);
} // namespace wccmmud::host
