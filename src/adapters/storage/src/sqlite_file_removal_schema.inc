constexpr const char* file_removal_modes_ddl =
    "CREATE TABLE sfx_file_removal_modes ("
    "operation_id BLOB PRIMARY KEY REFERENCES sfx_file_operations(operation_id), "
    "mode INTEGER NOT NULL CHECK(mode IN(1,2))) STRICT";

const std::string file_removal_migration_sql = std::string(file_removal_modes_ddl) + ";\n";

std::vector<SfxBaselineSchemaObject> file_removal_manifest() {
    auto result=editor_manifest();
    result.push_back({SfxBaselineSchemaObjectKind::table,"sfx_file_removal_modes",
        stored_definition_sha256(file_removal_modes_ddl)});
    return result;
}
