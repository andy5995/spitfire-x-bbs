constexpr const char* editor_preferences_ddl =
    "CREATE TABLE sfx_editor_preferences ("
    "account_id INTEGER PRIMARY KEY REFERENCES sfx_accounts(account_id) ON DELETE CASCADE, "
    "look INTEGER NOT NULL CHECK(look BETWEEN 0 AND 2), "
    "controls INTEGER NOT NULL CHECK(controls BETWEEN 0 AND 2)) STRICT";

constexpr const char* message_drafts_ddl =
    "CREATE TABLE sfx_message_drafts ("
    "account_id INTEGER PRIMARY KEY REFERENCES sfx_accounts(account_id) ON DELETE CASCADE, "
    "token BLOB NOT NULL CHECK(length(token)=16), "
    "kind INTEGER NOT NULL CHECK(kind BETWEEN 0 AND 2), echo_id INTEGER NOT NULL, "
    "recipient INTEGER, sysop_revision INTEGER, parent INTEGER, "
    "remote_network TEXT, source_aka TEXT, remote_address TEXT, remote_name TEXT, "
    "recipient_label TEXT NOT NULL, subject TEXT NOT NULL, "
    "body TEXT NOT NULL CHECK(length(CAST(body AS BLOB))<=1048576)) STRICT";

const std::string editor_migration_sql =
    std::string(editor_preferences_ddl) + ";\n" + message_drafts_ddl + ";\n";

std::vector<SfxBaselineSchemaObject> editor_manifest() {
    auto result = message_list_delete_manifest();
    result.push_back({SfxBaselineSchemaObjectKind::table,"sfx_editor_preferences",
        stored_definition_sha256(editor_preferences_ddl)});
    result.push_back({SfxBaselineSchemaObjectKind::table,"sfx_message_drafts",
        stored_definition_sha256(message_drafts_ddl)});
    return result;
}
