// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <array>
#include <bit>
#include <fstream>
#include "Common/SHA256.h"

namespace
{
    constexpr std::array<uint32_t, 64> K =
    {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
        0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
        0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
        0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
        0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };

    class SHA256Context
    {
        public:
            void update(std::span<const uint8_t> data)
            {
                totalBytes_ += static_cast<uint64_t>(data.size());

                for (const uint8_t byte : data)
                {
                    buffer_[bufferSize_++] = byte;

                    if (bufferSize_ == buffer_.size())
                    {
                        transform(buffer_.data());
                        bufferSize_ = 0;
                    }
                }
            }

            std::string finish()
            {
                const uint64_t bitLength = totalBytes_ * 8;

                // Append the SHA-256 padding marker.
                buffer_[bufferSize_++] = 0x80;

                // Reserve the last eight bytes for the length.
                if (bufferSize_ > 56)
                {
                    while (bufferSize_ < 64)
                        buffer_[bufferSize_++] = 0;

                    transform(buffer_.data());

                    bufferSize_ = 0;
                }

                while (bufferSize_ < 56)
                    buffer_[bufferSize_++] = 0;

                // Append the original message length in bits.
                for (int shift = 56; shift >= 0; shift -= 8)
                    buffer_[bufferSize_++] = static_cast<uint8_t>(bitLength >> shift);

                transform(buffer_.data());

                // Convert the final digest to lowercase hexadecimal.
                constexpr char hex[] = "0123456789abcdef";

                std::string digest;
                digest.reserve(64);

                for (const uint32_t word : state_)
                {
                    for (int shift = 28; shift >= 0; shift -= 4)
                    {
                        digest += hex[
                            (word >> shift) & 0x0F];
                    }
                }

                return digest;
            }

        private:
            std::array<uint32_t, 8> state_ =
            {
                0x6a09e667,
                0xbb67ae85,
                0x3c6ef372,
                0xa54ff53a,
                0x510e527f,
                0x9b05688c,
                0x1f83d9ab,
                0x5be0cd19
            };

            std::array<uint8_t, 64> buffer_{};

            std::size_t bufferSize_ = 0;

            uint64_t totalBytes_ = 0;

            void transform(const uint8_t* block)
            {
                std::array<uint32_t, 64> w{};

                // Read sixteen big-endian 32-bit words.
                for (std::size_t i = 0; i < 16; ++i)
                {
                    const std::size_t offset = i * 4;

                    w[i] = (static_cast<uint32_t>(block[offset]) << 24) |
                           (static_cast<uint32_t>(block[offset + 1]) << 16) |
                           (static_cast<uint32_t>(block[offset + 2]) << 8) |
                            static_cast<uint32_t>(block[offset + 3]);
                }

                // Extend the message schedule.
                for (std::size_t i = 16; i < 64; ++i)
                {
                    const uint32_t s0 =
                        std::rotr(w[i - 15], 7) ^
                        std::rotr(w[i - 15], 18) ^
                        (w[i - 15] >> 3);

                    const uint32_t s1 =
                        std::rotr(w[i - 2], 17) ^
                        std::rotr(w[i - 2], 19) ^
                        (w[i - 2] >> 10);

                    w[i] =
                        w[i - 16] +
                        s0 +
                        w[i - 7] +
                        s1;
                }

                uint32_t a = state_[0];
                uint32_t b = state_[1];
                uint32_t c = state_[2];
                uint32_t d = state_[3];
                uint32_t e = state_[4];
                uint32_t f = state_[5];
                uint32_t g = state_[6];
                uint32_t h = state_[7];

                // Perform the 64 compression rounds.
                for (std::size_t i = 0; i < 64; ++i)
                {
                    const uint32_t S1 = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
                    const uint32_t ch = (e & f) ^ (~e & g);
                    const uint32_t temp1 = h + S1 + ch + K[i] + w[i];
                    const uint32_t S0 = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
                    const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
                    const uint32_t temp2 = S0 + maj;

                    h = g;
                    g = f;
                    f = e;
                    e = d + temp1;
                    d = c;
                    c = b;
                    b = a;
                    a = temp1 + temp2;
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
}

std::string SHA256::calculate(std::span<const uint8_t> data)
{
    SHA256Context context;

    context.update(data);

    return context.finish();
}

std::string SHA256::calculateFile(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);

    if (!file)
        return {};

    SHA256Context context;

    std::array<uint8_t, 4096> buffer{};

    while (file)
    {
        file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));

        const auto bytesRead = file.gcount();

        if (bytesRead > 0)
            context.update(std::span<const uint8_t>(buffer.data(), static_cast<std::size_t>(bytesRead)));
    }

    if (file.bad() || !file.eof())
        return {};

    return context.finish();
}
