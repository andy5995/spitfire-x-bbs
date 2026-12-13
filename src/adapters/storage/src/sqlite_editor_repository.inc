namespace message_detail {
bool editor_schema(sqlite3* db) {
    SqliteStatement version(db,"PRAGMA user_version","read editor schema");
    return version.row() && version.int64(0)>=32;
}

bool remove_saved_draft(sqlite3* db, app::AccountId account, app::Identifier128 token) {
    if(!editor_schema(db))return false;
    SqliteStatement row(db,"DELETE FROM sfx_message_drafts WHERE account_id=?1 AND token=?2","delete caller draft");
    row.bind(1,account);row.bind(2,token);row.step();
    return sqlite3_changes(db)==1;
}
} // namespace message_detail

application::StorageResult<application::MessageEditorPreferences> SqliteAccountRepository::editor_preferences(const application::MessageActor& caller) {
    return impl_->readers_.read<application::MessageEditorPreferences>("load editor preferences",[caller](sqlite3* db) {
        message_detail::ReadSnapshot snapshot(db);
        message_detail::actor(db,caller);
        if(!message_detail::editor_schema(db))return application::MessageEditorPreferences{};
        SqliteStatement row(db,"SELECT look,controls FROM sfx_editor_preferences WHERE account_id=?1","read editor preferences");
        row.bind(1,caller.account);
        return row.row()?application::MessageEditorPreferences{
            static_cast<application::MessageEditorLook>(row.int64(0)),
            static_cast<application::MessageEditorControls>(row.int64(1))}:application::MessageEditorPreferences{};
    });
}

application::StorageStatus SqliteAccountRepository::set_editor_preference(const application::MessageActor& caller,unsigned option) {
    if(option<1 || option>6)return invalid("validate editor preference");
    return impl_->mutate("save editor preference",512,[caller,option](sqlite3* db,auto&) {
        message_detail::actor(db,caller);
        if(!message_detail::editor_schema(db))return SQLITE_ABORT;
        const bool look=option<=3;
        SqliteStatement row(db,look?
            "INSERT INTO sfx_editor_preferences VALUES(?1,?2,0) ON CONFLICT(account_id) "
            "DO UPDATE SET look=excluded.look,controls=excluded.controls":
            "INSERT INTO sfx_editor_preferences VALUES(?1,0,?2) ON CONFLICT(account_id) DO UPDATE SET controls=excluded.controls",
            "save editor choice");
        row.bind(1,caller.account);
        row.bind(2,static_cast<std::int64_t>(look?option-1:option-4));row.step();
        return SQLITE_OK;
    }).status;
}

application::StorageResult<std::optional<application::SavedMessageDraft>> SqliteAccountRepository::saved_draft(const application::MessageActor& caller) {
    return impl_->readers_.read<std::optional<application::SavedMessageDraft>>("load message draft",[caller](sqlite3* db) -> std::optional<application::SavedMessageDraft> {
        message_detail::ReadSnapshot snapshot(db);
        message_detail::actor(db,caller);
        if(!message_detail::editor_schema(db))return {};
        SqliteStatement row(db,"SELECT token,kind,echo_id,recipient,sysop_revision,parent,remote_network,source_aka,"
            "remote_address,remote_name,recipient_label,subject,body FROM sfx_message_drafts WHERE account_id=?1","read caller draft");
        row.bind(1,caller.account);
        if(!row.row())return {};
        application::SavedMessageDraft draft;
        draft.token=row.identifier(0);
        draft.target.kind=static_cast<application::MessageKind>(row.int64(1));
        draft.target.echo={row.int64(2)};
        if(!row.is_null(3))draft.target.recipient=row.int64(3);
        if(!row.is_null(4))draft.target.sysop_assignment_revision=row.int64(4);
        if(!row.is_null(5))draft.parent=application::MessageId{row.int64(5)};
        if(!row.is_null(6))draft.target.remote=application::MessageRemoteTarget{row.text(6),row.text(7),row.text(8),row.text(9)};
        draft.to=row.text(10);draft.subject=row.text(11);draft.body=row.text(12);
        return draft;
    });
}

application::StorageStatus SqliteAccountRepository::save_draft(const application::MessageActor& caller,
    const application::SavedMessageDraft& draft,std::optional<application::Identifier128> expected) {
    if(!draft.token.valid() || draft.to.size()>160 || draft.body.size()>application::kMessageBodyBytes ||
        application::validate_message_subject(draft.subject,false)!=application::MessageValidation::valid)
        return invalid("validate message draft");
    return impl_->mutate("save message draft",draft.body.size()+4096,[caller,draft,expected](sqlite3* db,auto&) {
        message_detail::actor(db,caller);
        if(!message_detail::editor_schema(db))return SQLITE_ABORT;
        if(expected && !message_detail::remove_saved_draft(db,caller.account,*expected))return SQLITE_ABORT;
        SqliteStatement row(db,"INSERT INTO sfx_message_drafts VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14) "
            "ON CONFLICT(account_id) DO NOTHING","write caller draft");
        row.bind(1,caller.account);row.bind(2,draft.token);
        row.bind(3,static_cast<std::int64_t>(draft.target.kind));row.bind(4,draft.target.echo.value);
        if(draft.target.recipient)row.bind(5,*draft.target.recipient);else row.bind_null(5);
        if(draft.target.sysop_assignment_revision)row.bind(6,*draft.target.sysop_assignment_revision);else row.bind_null(6);
        if(draft.parent)row.bind(7,draft.parent->value);else row.bind_null(7);
        if(draft.target.remote) {
            const auto& remote=*draft.target.remote;
            row.bind(8,remote.network);row.bind(9,remote.source_aka);row.bind(10,remote.address);row.bind(11,remote.name);
        } else for(int field=8;field<=11;++field)row.bind_null(field);
        row.bind(12,draft.to);row.bind(13,draft.subject);row.bind(14,draft.body);row.step();
        return sqlite3_changes(db)==1?SQLITE_OK:SQLITE_ABORT;
    }).status;
}

application::StorageStatus SqliteAccountRepository::delete_draft(const application::MessageActor& caller,application::Identifier128 expected) {
    return impl_->mutate("delete message draft",512,[caller,expected](sqlite3* db,auto&) {
        message_detail::actor(db,caller);
        return message_detail::remove_saved_draft(db,caller.account,expected)?SQLITE_OK:SQLITE_ABORT;
    }).status;
}
