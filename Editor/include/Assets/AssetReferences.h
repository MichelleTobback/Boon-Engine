#pragma once

#include "Assets/AssetDatabase.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace BoonEditor
{
    // A read-only view of the asset dependency graph.  Rebuild never loads or
    // modifies an asset; it only consumes registry metadata and source JSON.
    class AssetReferences
    {
    public:
        void Rebuild(AssetDatabase& db);
        std::vector<Boon::AssetHandle> Dependencies(Boon::AssetHandle asset) const;
        std::vector<Boon::AssetHandle> Users(Boon::AssetHandle asset) const;
        std::vector<Boon::AssetHandle> Missing() const;

        std::vector<std::string> Errors;

    private:
        std::unordered_map<Boon::AssetHandle, std::vector<Boon::AssetHandle>> m_Dependencies;
        std::unordered_map<Boon::AssetHandle, std::vector<Boon::AssetHandle>> m_Users;
        std::vector<Boon::AssetHandle> m_Missing;
    };
}
