#pragma once
// N0: fronteira declarada em TOML (config/fronteiras_us.toml).
//
//   [[fronteira]]
//   endereco    = 0x8C08BD00
//   tipo        = "direta"            # ou "indireta"
//   familia     = "shinobi"
//   subsistemas = ["sistema"]
//   provedor    = "legado"            # "nativo" quando um subsistema N1-N9 assumir
//   nome        = ""
//   repasse     = true                # opcional: o slot nativo so observa ou ajusta e chama o corpo recompilado; fica "legado"
#include "closure.h"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace bs::hwscan {

struct DeclaredBoundary {
    std::map<uint32_t, BoundaryEntry> entries;
    std::map<uint32_t, std::string>   providers;  // endereco -> "legado" | "nativo"
    std::set<uint32_t>                passthrough;  // `repasse = true`
};

std::string      boundary_toml(const std::map<uint32_t, BoundaryEntry>& b,
                               const std::map<uint32_t, std::string>& providers = {},
                               const std::set<uint32_t>& passthrough = {});
// N8: o rotulo tem de acompanhar os slots nativos do config ([native] slots): com slot e sem `repasse`, "nativo"; o resto,
// "legado". Devolve os enderecos com o rotulo errado
std::vector<uint32_t> stale_providers(const DeclaredBoundary& d, const std::set<uint32_t>& native_slots);
DeclaredBoundary parse_boundary(const std::string& text);  // lanca std::runtime_error
DeclaredBoundary load_boundary(const std::filesystem::path& p);

} // namespace bs::hwscan
