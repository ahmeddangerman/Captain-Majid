#include "captain/restart_execution_provider.hpp"
#include "captain/match_save.hpp"
#include "captain/shot_content.hpp"
#include <memory>
#include <sstream>
#include <stdexcept>

namespace captain {
namespace {
std::unique_ptr<ShotContent> parse_shot_content_heap(const std::string& bytes) {
    std::istringstream input(bytes,std::ios::binary);
    return std::make_unique<ShotContent>(load_shot_content(input));
}
}
RestartExecutionProvider load_restart_execution_provider(
    const std::string& base_pack_bytes,const std::string& provider_pack_bytes) {
    constexpr std::size_t header_size=8;
    constexpr std::size_t restart_extension_size=51;
    constexpr std::size_t field_extension_size=186;
    if(base_pack_bytes.size()<header_size ||
       (base_pack_bytes[7]!='l' && base_pack_bytes[7]!='m'))
        throw std::invalid_argument("Supplemental restart execution requires an old l/m base pack");
    if(provider_pack_bytes.size()<header_size || provider_pack_bytes[7]!='n')
        throw std::invalid_argument("Supplemental restart provider requires an explicit n pack");

    // Parse the same buffers whose identities are returned. In particular, a
    // truncated extension or trailing bytes must not pass a prefix comparison.
    const auto base_ptr=parse_shot_content_heap(base_pack_bytes);
    const auto provider_ptr=parse_shot_content_heap(provider_pack_bytes);
    const auto& base=*base_ptr;
    const auto& provider=*provider_ptr;
    if(base.boundary_restart || !provider.boundary_restart)
        throw std::invalid_argument("Missing or ambiguous supplemental restart content");
    if(!base.ai_keeper_choice || !provider.ai_keeper_choice ||
       base.ai_keeper_choice->team_id!=provider.ai_keeper_choice->team_id)
        throw std::invalid_argument("Supplemental restart provider selected team differs from its base");
    if(base.source_payload_sha256!=provider.source_payload_sha256)
        throw std::invalid_argument("Supplemental restart provider source identity differs from its base");

    // These are format section lengths, not original table values. Every byte
    // shared by the two formats must match, including team/profile/recipient
    // data. No other providers from n/m are silently added to the old base.
    auto common=provider_pack_bytes;
    if(common.size()<header_size+restart_extension_size)
        throw std::invalid_argument("Truncated supplemental restart provider section");
    common.resize(common.size()-restart_extension_size);
    common[7]='m';
    if(base_pack_bytes[7]=='l') {
        if(common.size()<header_size+field_extension_size)
            throw std::invalid_argument("Truncated supplemental field content section");
        common.resize(common.size()-field_extension_size);
        common[7]='l';
    }
    if(common!=base_pack_bytes)
        throw std::invalid_argument("Supplemental restart provider common content differs from its base");

    validate_boundary_restart_content(*provider.boundary_restart);
    RestartExecutionProvider result{};
    result.restart=*provider.boundary_restart;
    result.base_content_identity=match_content_identity(base_pack_bytes,{},{});
    result.provider_content_identity=match_content_identity(provider_pack_bytes,{},{});
    result.selected_team=provider.ai_keeper_choice->team_id;
    return result;
}
}
