#include <eosio/action.hpp>
#include <eosio/crypto.hpp>
#include <eosio/eosio.hpp>
#include <eosio/singleton.hpp>
#include <algorithm>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>

using namespace eosio;

/**
 * Educational weighted loot table (CDF + std::lower_bound) using orng.wax VRF.
 *
 * Teaches:
 * - Cumulative Distribution Function (CDF) prefix-sum table for O(log N) loot lookup
 * - Rejection sampling over uint64_t to eliminate modulo bias when mapping VRF bytes to [0, total_weight)
 * - Root randomness strictly from orng.wax VRF (receiverand / randnotify), expanded via chained sha256 only if rejected
 * - Idempotent single-resolution job state and RAM cleanup
 *
 * Educational example — not deployed on mainnet and not audited.
 */
CONTRACT px_weighted_loot : public contract {
public:
    using contract::contract;

    static constexpr name ORNG_CONTRACT = "orng.wax"_n;
    static constexpr uint32_t MAX_REJECTS = 16;

    struct loot_tier {
        uint32_t item_id = 0;
        uint64_t cumulative_weight = 0; // strictly increasing prefix sum
    };

    struct [[eosio::table]] loot_config {
        std::vector<loot_tier> cdf;
        uint64_t total_weight = 0;
    };

    struct [[eosio::table]] roll_job {
        uint64_t assoc_id = 0;
        name player;
        bool resolved = false;
        uint32_t won_item_id = 0;

        uint64_t primary_key() const { return assoc_id; }
    };

    using config_singleton = singleton<"lootcfg"_n, loot_config>;
    using jobs_table = multi_index<"jobs"_n, roll_job>;

    [[eosio::action]]
    void settable(const std::vector<uint32_t>& item_ids, const std::vector<uint64_t>& weights) {
        require_auth(get_self());
        check(!item_ids.empty() && item_ids.size() == weights.size(), "mismatched item_ids and weights");
        check(item_ids.size() <= 64, "max 64 loot tiers");

        loot_config cfg{};
        uint64_t running = 0;
        for (size_t i = 0; i < weights.size(); ++i) {
            check(weights[i] > 0, "weight must be positive");
            check(running <= UINT64_MAX - weights[i], "total weight overflow");
            running += weights[i];
            cfg.cdf.push_back(loot_tier{item_ids[i], running});
        }
        cfg.total_weight = running;

        config_singleton cs(get_self(), get_self().value);
        cs.set(cfg, get_self());
    }

    [[eosio::action]]
    void requestroll(uint64_t assoc_id, const name& player, uint64_t signing_value) {
        require_auth(player);
        check(signing_value > 0, "signing_value must be non-zero");

        config_singleton cs(get_self(), get_self().value);
        check(cs.exists() && cs.get().total_weight > 0, "loot table not configured");

        jobs_table jobs(get_self(), get_self().value);
        check(jobs.find(assoc_id) == jobs.end(), "assoc_id already exists");

        jobs.emplace(player, [&](auto& j) {
            j.assoc_id = assoc_id;
            j.player = player;
            j.resolved = false;
            j.won_item_id = 0;
        });

        action(
            permission_level{get_self(), "active"_n},
            ORNG_CONTRACT,
            "requestrand"_n,
            std::make_tuple(assoc_id, signing_value, get_self())
        ).send();
    }

    [[eosio::action]]
    void receiverand(uint64_t assoc_id, const checksum256& random_value) {
        require_auth(ORNG_CONTRACT);
        resolve_roll(assoc_id, random_value);
    }

    [[eosio::on_notify("orng.wax::randnotify")]]
    void on_randnotify(const name& dapp, uint64_t assoc_id, const checksum256& random_value) {
        check(get_first_receiver() == ORNG_CONTRACT, "unexpected oracle contract");
        if (dapp != get_self()) return;
        resolve_roll(assoc_id, random_value);
    }

    [[eosio::action]]
    void clearjob(uint64_t assoc_id) {
        jobs_table jobs(get_self(), get_self().value);
        auto it = jobs.find(assoc_id);
        check(it != jobs.end() && it->resolved, "resolved job not found");
        check(has_auth(it->player) || has_auth(get_self()), "missing authority");
        jobs.erase(it);
    }

private:
    static uint64_t read_le64(const std::array<uint8_t, 32>& b, size_t offset) {
        uint64_t v = 0;
        for (size_t i = 0; i < 8; ++i) {
            v |= static_cast<uint64_t>(b[offset + i]) << (i * 8);
        }
        return v;
    }

    static uint64_t unbiased_sample(const checksum256& vrf_root, uint64_t bound) {
        // Rejection sampling: accept only values < floor((2^64) / bound) * bound
        const uint64_t threshold = (UINT64_MAX - bound + 1ULL) % bound;
        checksum256 cur = vrf_root;
        for (uint32_t attempt = 0; attempt < MAX_REJECTS; ++attempt) {
            const auto bytes = cur.extract_as_byte_array();
            for (size_t off = 0; off < 32; off += 8) {
                const uint64_t candidate = read_le64(bytes, off);
                if (candidate >= threshold) {
                    return candidate % bound;
                }
            }
            // Expand VRF root seed only if all 4 lanes were rejected.
            cur = sha256(reinterpret_cast<const char*>(bytes.data()), 32);
        }
        check(false, "rejection sampling cap reached");
        return 0;
    }

    void resolve_roll(uint64_t assoc_id, const checksum256& vrf_root) {
        config_singleton cs(get_self(), get_self().value);
        check(cs.exists(), "loot table not configured");
        const auto cfg = cs.get();

        jobs_table jobs(get_self(), get_self().value);
        auto jit = jobs.find(assoc_id);
        check(jit != jobs.end() && !jit->resolved, "unresolved job not found");

        const uint64_t target = unbiased_sample(vrf_root, cfg.total_weight);
        // Binary search (lower_bound) for first tier with cumulative_weight > target.
        auto tit = std::upper_bound(
            cfg.cdf.begin(),
            cfg.cdf.end(),
            target,
            [](uint64_t val, const loot_tier& t) { return val < t.cumulative_weight; }
        );
        check(tit != cfg.cdf.end(), "cdf lookup failed");

        jobs.modify(jit, same_payer, [&](auto& j) {
            j.resolved = true;
            j.won_item_id = tit->item_id;
        });
    }
};
