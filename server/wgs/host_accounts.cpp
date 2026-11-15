#include "host_accounts.hpp"

#include <array>
#include <cctype>
#include <chrono>
#include <cstring>
#include <ctime>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>

namespace wccmmud::host
{
    namespace
    {
        constexpr std::uint32_t kIterations = 20000;
        constexpr const char *kHeader =
            "# wgserver accounts v1: user-id, gender, salt, iterations, pbkdf2-sha256, created";

        class Sha256
        {
            public:
                void update(const std::uint8_t *data, std::size_t size)
                {
                    for (std::size_t i = 0; i < size; ++i)
                    {
                        block_[blockSize_++] = data[i];
                        if (blockSize_ == 64)
                        {
                            transform();
                            bits_ += 512;
                            blockSize_ = 0;
                        }
                    }
                }

                void update(const std::string &text)
                {
                    update(reinterpret_cast<const std::uint8_t *>(text.data()), text.size());
                }

                std::array<std::uint8_t, 32> finish()
                {
                    const std::uint64_t totalBits = bits_ + static_cast<std::uint64_t>(blockSize_) * 8;
                    block_[blockSize_++] = 0x80;
                    if (blockSize_ > 56)
                    {
                        while (blockSize_ < 64)
                        {
                            block_[blockSize_++] = 0;
                        }
                        transform();
                        blockSize_ = 0;
                    }
                    while (blockSize_ < 56)
                    {
                        block_[blockSize_++] = 0;
                    }
                    for (int i = 7; i >= 0; --i)
                    {
                        block_[blockSize_++] = static_cast<std::uint8_t>(totalBits >> (i * 8));
                    }
                    transform();
                    std::array<std::uint8_t, 32> digest{};
                    for (std::size_t i = 0; i < 8; ++i)
                    {
                        for (std::size_t j = 0; j < 4; ++j)
                        {
                            digest[i * 4 + j] = static_cast<std::uint8_t>(state_[i] >> (24 - j * 8));
                        }
                    }
                    return digest;
                }

            private:
                std::array<std::uint32_t, 8> state_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                                    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
                std::array<std::uint8_t, 64> block_{};
                std::size_t blockSize_ = 0;
                std::uint64_t bits_ = 0;

                static std::uint32_t rotate(std::uint32_t value, int count)
                {
                    return (value >> count) | (value << (32 - count));
                }

                void transform()
                {
                    static constexpr std::array<std::uint32_t, 64> k{
                        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
                        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
                        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
                        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
                        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
                        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
                        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
                        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
                    std::array<std::uint32_t, 64> w{};
                    for (std::size_t i = 0; i < 16; ++i)
                    {
                        w[i] = (static_cast<std::uint32_t>(block_[i * 4]) << 24) |
                               (static_cast<std::uint32_t>(block_[i * 4 + 1]) << 16) |
                               (static_cast<std::uint32_t>(block_[i * 4 + 2]) << 8) | block_[i * 4 + 3];
                    }
                    for (std::size_t i = 16; i < 64; ++i)
                    {
                        const auto s0 = rotate(w[i - 15], 7) ^ rotate(w[i - 15], 18) ^ (w[i - 15] >> 3);
                        const auto s1 = rotate(w[i - 2], 17) ^ rotate(w[i - 2], 19) ^ (w[i - 2] >> 10);
                        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
                    }
                    auto a = state_[0], b = state_[1], c = state_[2], d = state_[3];
                    auto e = state_[4], f = state_[5], g = state_[6], h = state_[7];
                    for (std::size_t i = 0; i < 64; ++i)
                    {
                        const auto t1 =
                            h + (rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
                        const auto t2 = (rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
                        h = g;
                        g = f;
                        f = e;
                        e = d + t1;
                        d = c;
                        c = b;
                        b = a;
                        a = t1 + t2;
                    }
                    state_[0] += a;
                    state_[1] += b;
                    state_[2] += c;
                    state_[3] += d;
                    state_[4] += e;
                    state_[5] += f;
                    state_[6] += g;
                    state_[7] += h;
                }
        };

        using Digest = std::array<std::uint8_t, 32>;

        Digest hmacSha256(const std::string &key, const std::uint8_t *message, std::size_t size)
        {
            std::array<std::uint8_t, 64> block{};
            if (key.size() > block.size())
            {
                Sha256 shortened;
                shortened.update(key);
                const auto digest = shortened.finish();
                std::memcpy(block.data(), digest.data(), digest.size());
            }
            else
            {
                std::memcpy(block.data(), key.data(), key.size());
            }
            std::array<std::uint8_t, 64> inner{};
            std::array<std::uint8_t, 64> outer{};
            for (std::size_t i = 0; i < block.size(); ++i)
            {
                inner[i] = block[i] ^ 0x36;
                outer[i] = block[i] ^ 0x5c;
            }
            Sha256 first;
            first.update(inner.data(), inner.size());
            first.update(message, size);
            const auto innerDigest = first.finish();
            Sha256 second;
            second.update(outer.data(), outer.size());
            second.update(innerDigest.data(), innerDigest.size());
            return second.finish();
        }

        std::string hex(const std::uint8_t *data, std::size_t size)
        {
            static constexpr char digits[] = "0123456789abcdef";
            std::string text;
            text.reserve(size * 2);
            for (std::size_t i = 0; i < size; ++i)
            {
                text.push_back(digits[data[i] >> 4]);
                text.push_back(digits[data[i] & 0x0f]);
            }
            return text;
        }

        std::string randomSalt()
        {
            std::random_device device;
            std::array<std::uint8_t, 16> salt{};
            for (auto &byte : salt)
            {
                byte = static_cast<std::uint8_t>(device());
            }
            return hex(salt.data(), salt.size());
        }

        std::string utcNow()
        {
            const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
            std::tm parts{};
#ifdef _WIN32
            gmtime_s(&parts, &now);
#else
            gmtime_r(&now, &parts);
#endif
            char text[32] = {};
            std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ", &parts);
            return text;
        }

        // Compares without stopping at the first difference.
        bool sameText(const std::string &left, const std::string &right)
        {
            if (left.size() != right.size())
            {
                return false;
            }
            unsigned char difference = 0;
            for (std::size_t i = 0; i < left.size(); ++i)
            {
                difference |= static_cast<unsigned char>(left[i] ^ right[i]);
            }
            return difference == 0;
        }

        std::vector<std::string> splitTabs(const std::string &line)
        {
            std::vector<std::string> fields;
            std::size_t start = 0;
            for (;;)
            {
                const auto tab = line.find('\t', start);
                fields.push_back(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
                if (tab == std::string::npos)
                {
                    return fields;
                }
                start = tab + 1;
            }
        }
    } // namespace

    std::string sha256Hex(const std::string &bytes)
    {
        Sha256 hash;
        hash.update(bytes);
        const auto digest = hash.finish();
        return hex(digest.data(), digest.size());
    }

    std::string passwordHash(const std::string &password, const std::string &salt, std::uint32_t iterations)
    {
        // PBKDF2 with one 32-byte block: U1 = HMAC(P, S || INT(1)), Un = HMAC(P, Un-1), result = U1 ^ ... ^ Un.
        std::string first = salt;
        first.append("\x00\x00\x00\x01", 4);
        auto u = hmacSha256(password, reinterpret_cast<const std::uint8_t *>(first.data()), first.size());
        auto result = u;
        for (std::uint32_t round = 1; round < iterations; ++round)
        {
            u = hmacSha256(password, u.data(), u.size());
            for (std::size_t i = 0; i < result.size(); ++i)
            {
                result[i] ^= u[i];
            }
        }
        return hex(result.data(), result.size());
    }

    std::string accountKey(const std::string &userId)
    {
        std::string key = userId;
        for (char &c : key)
        {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return key;
    }

    namespace
    {
        // SIGNUP.C issupc(): a character Worldgroup accepts in a new User-ID.
        bool signupCharacter(const ServerConfig &config, char c)
        {
            const auto byte = static_cast<unsigned char>(c);
            switch (c)
            {
            case '.':
            case ' ':
            case ',':
            case '-':
            case '\'':
                return config.usernamePunctuation;
            default:
                return byte < 128 && (std::isalpha(byte) || c == '_' || (config.usernameDigits && std::isdigit(byte)));
            }
        }

        // SIGNUP.C isuplo(): all lower case or ALL UPPER CASE, which Worldgroup recapitalizes.
        bool singleCase(const std::string &text)
        {
            bool lower = true;
            bool upper = true;
            for (const char c : text)
            {
                const auto byte = static_cast<unsigned char>(c);
                lower = lower && !std::isupper(byte);
                upper = upper && !std::islower(byte);
            }
            return lower || upper;
        }
    } // namespace

    UserIdProblem checkUserId(const ServerConfig &config, std::string &userId)
    {
        // SIGNUP.C valuid(), in its order. Trailing blanks are stripped first, as makhdl() does.
        while (!userId.empty() && userId.back() == ' ')
        {
            userId.pop_back();
        }
        bool space = false;
        std::size_t index = 0;
        for (; index < userId.size() && signupCharacter(config, userId[index]); ++index)
        {
            if (userId[index] == ' ')
            {
                if (space)
                {
                    break;
                }
                space = true;
            }
            else
            {
                space = false;
            }
        }
        if (userId.empty() || index != userId.size() || std::isspace(static_cast<unsigned char>(userId[0])) ||
            std::ispunct(static_cast<unsigned char>(userId[0])))
        {
            return UserIdProblem::invalid;
        }
        const auto key = accountKey(userId);
        if (key == "new" || key == "the" || key == "off" || key == "all")
        {
            return UserIdProblem::reserved;
        }
        if (userId.size() < config.usernameMinimum)
        {
            return UserIdProblem::tooShort;
        }
        if (userId.size() > config.usernameMaximum)
        {
            return UserIdProblem::tooLong;
        }
        // SIGNUP.C zonkhl(): a User-ID in one case is capitalized word by word.
        if (singleCase(userId))
        {
            bool wordStart = true;
            for (char &c : userId)
            {
                const auto byte = static_cast<unsigned char>(c);
                c = static_cast<char>(wordStart ? std::toupper(byte) : std::tolower(byte));
                wordStart = c == ' ';
            }
        }
        return UserIdProblem::none;
    }

    bool easyPassword(const std::string &userId, const std::string &password)
    {
        // SIGNUP.C valupsw().
        return accountKey(password) == accountKey(userId) || accountKey(password) == "password";
    }

    std::string passwordForHash(const std::string &password)
    {
        // Worldgroup compares passwords without regard to case (sameas), so they are hashed in upper case.
        std::string upper = password;
        for (char &c : upper)
        {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        return upper;
    }

    AccountStore::AccountStore(std::filesystem::path path) : path_(std::move(path))
    {
        std::ifstream file(path_, std::ios::binary);
        if (!file)
        {
            return;
        }
        std::string line;
        std::size_t number = 0;
        while (std::getline(file, line))
        {
            ++number;
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            if (line.empty() || line[0] == '#')
            {
                continue;
            }
            const auto fields = splitTabs(line);
            if (fields.size() != 6 || fields[0].empty() || fields[2].empty() || fields[4].size() != 64)
            {
                throw std::runtime_error(path_.u8string() + ": line " + std::to_string(number) + " is not an account");
            }
            Account account;
            account.userId = fields[0];
            account.gender = fields[1];
            account.salt = fields[2];
            account.iterations = static_cast<std::uint32_t>(std::stoul(fields[3]));
            account.hash = fields[4];
            account.created = fields[5];
            if (find(account.userId))
            {
                throw std::runtime_error(path_.u8string() + ": line " + std::to_string(number) + " repeats User-ID " +
                                         account.userId);
            }
            accounts_.push_back(std::move(account));
        }
    }

    const Account *AccountStore::find(const std::string &userId) const
    {
        const auto key = accountKey(userId);
        for (const auto &account : accounts_)
        {
            if (accountKey(account.userId) == key)
            {
                return &account;
            }
        }
        return nullptr;
    }

    bool AccountStore::verify(const std::string &userId, const std::string &password) const
    {
        const auto *account = find(userId);
        if (!account)
        {
            // Spend the same time as a real check so a missing User-ID is not visible from timing.
            passwordHash(password, "0000000000000000", kIterations);
            return false;
        }
        if (sameText(passwordHash(passwordForHash(password), account->salt, account->iterations), account->hash))
        {
            return true;
        }
        // Accounts made by v0.4.0 hashed the password as typed.
        return sameText(passwordHash(password, account->salt, account->iterations), account->hash);
    }

    bool AccountStore::create(const std::string &userId, const std::string &password, const std::string &gender)
    {
        if (find(userId))
        {
            return false;
        }
        Account account;
        account.userId = userId;
        account.gender = gender;
        account.salt = randomSalt();
        account.iterations = kIterations;
        account.hash = passwordHash(passwordForHash(password), account.salt, account.iterations);
        account.created = utcNow();
        accounts_.push_back(std::move(account));
        try
        {
            save();
        }
        catch (...)
        {
            accounts_.pop_back();
            throw;
        }
        return true;
    }

    void AccountStore::save() const
    {
        std::filesystem::create_directories(path_.parent_path());
        auto temporary = path_;
        temporary += ".tmp";
        {
            std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
            if (!file)
            {
                throw std::runtime_error("cannot write " + temporary.u8string());
            }
            file << kHeader << '\n';
            for (const auto &account : accounts_)
            {
                file << account.userId << '\t' << account.gender << '\t' << account.salt << '\t' << account.iterations
                     << '\t' << account.hash << '\t' << account.created << '\n';
            }
            file.flush();
            if (!file)
            {
                throw std::runtime_error("cannot write " + temporary.u8string());
            }
        }
        std::error_code error;
        std::filesystem::rename(temporary, path_, error);
        if (error)
        {
            // Some platforms will not rename over an existing file.
            std::filesystem::remove(path_);
            std::filesystem::rename(temporary, path_);
        }
    }
} // namespace wccmmud::host
