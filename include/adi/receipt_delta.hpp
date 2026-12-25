#pragma once

#include "adi/sha256.hpp"
#include <charconv>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace adi::replay {

// One serialized reader per trust boundary. The host independently pins the
// desired state. Receipt presence alone does not certify a verdict or action.
class ReceiptMirror {
    static constexpr std::size_t limit = 100000;
    std::map<std::string, std::string> active_;
    std::string scope_;
    std::string root_{"-"};
    std::uint64_t epoch_{};

    static void require(bool ok) {
        if (!ok) throw std::invalid_argument("invalid receipt delta");
    }

    static std::string_view take(std::string_view& input, char delimiter) {
        const auto pos = input.find_first_of(" \n");
        require(pos != std::string_view::npos && pos != 0 && input[pos] == delimiter);
        const auto field = input.substr(0, pos);
        input.remove_prefix(pos + 1);
        return field;
    }

    static std::uint64_t number(std::string_view s) {
        require(s.size() == 1 || s.front() != '0');
        std::uint64_t n{};
        const auto end = s.data() + s.size();
        const auto [next, ec] = std::from_chars(s.data(), end, n);
        require(ec == std::errc{} && next == end);
        return n;
    }

    static bool identifier(std::string_view s) {
        return !s.empty() && s.size() <= 64 && s.find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")
            == std::string_view::npos;
    }

    static bool digest(std::string_view s) {
        return s.size() == 64 && s.find_first_not_of("0123456789abcdef")
            == std::string_view::npos;
    }

public:
    ReceiptMirror() = default;

    [[nodiscard]] const std::map<std::string, std::string>& receipts() const noexcept {
        return active_;
    }
    [[nodiscard]] std::string root() const { return root_; }

    void apply(const std::string& frame, const std::string& trusted_scope,
               std::uint64_t trusted_epoch, const std::string& trusted_root) {
        apply_version(frame, trusted_scope, trusted_epoch, trusted_root, "ptah33");
    }

private:
    friend class ComponentMirror;
    void apply_version(const std::string& frame, const std::string& trusted_scope,
                       std::uint64_t trusted_epoch, const std::string& trusted_root,
                       std::string_view version) {
        // A put line at the maximum identifier length occupies 134 bytes.
        require(frame.size() <= 256 + 134 * limit);
        std::string_view rest{frame};
        require(take(rest, ' ') == version);
        std::string scope{take(rest, ' ')};
        require(identifier(scope) && scope == trusted_scope &&
                (scope_.empty() || scope == scope_));
        const auto epoch = take(rest, ' ');
        require(number(epoch) == trusted_epoch && trusted_epoch > epoch_);
        require(take(rest, ' ') == root_);
        const auto target = take(rest, ' ');
        require(digest(target) && target == trusted_root);
        const auto count = number(take(rest, '\n'));
        require(count <= limit);

        auto staged = active_;
        std::string_view previous;
        for (std::uint64_t i = 0; i < count; ++i) {
            const auto op = take(rest, ' ');
            require(op == "put" || op == "drop");
            const auto id = take(rest, op == "put" ? ' ' : '\n');
            require(identifier(id) && id > previous);
            previous = id;
            if (op == "drop") {
                require(staged.erase(std::string{id}) == 1);
            } else {
                const auto sha = take(rest, '\n');
                require(digest(sha));
                auto& entry = staged[std::string{id}];
                require(entry != sha);
                entry = sha;
            }
        }
        require(rest == "end\n" && staged.size() <= limit);

        Sha256 hash;
        hash.update(std::string(version) + " ");
        hash.update(scope);
        hash.update(" ");
        hash.update(epoch);
        hash.update("\n");
        for (const auto& [id, sha] : staged) {
            hash.update(id);
            hash.update(" ");
            hash.update(sha);
            hash.update("\n");
        }
        auto computed = hash.hex_digest();
        require(computed == target);

        active_.swap(staged);
        scope_.swap(scope);
        root_.swap(computed);
        epoch_ = trusted_epoch;
    }
};

// Explicit PTAH-36 client. Never infer a protocol from an untrusted frame.
// Start a new independently pinned stream when migrating from ReceiptMirror.
class ComponentMirror {
public:
    [[nodiscard]] const auto& receipts() const noexcept { return state_.receipts(); }
    [[nodiscard]] std::string root() const { return state_.root(); }
    void apply(const std::string& frame, const std::string& trusted_scope,
               std::uint64_t trusted_epoch, const std::string& trusted_root) {
        state_.apply_version(frame, trusted_scope, trusted_epoch, trusted_root, "ptah36");
    }
private:
    ReceiptMirror state_;
};
} // namespace adi::replay
