using EditorCommand=app::MessageEditorCommand;
using EditorKey=app::MessageEditorKey;

struct EditorCommandFixture {
    app::MessageEditorState editor{200};
    app::MessageControlKeys controls;
    app::MessageEditorKeyDecoder decoder;

    EditorCommandFixture(app::MessageEditorControls scheme,std::string_view body,std::size_t at=0)
        :controls(editor,scheme) {
        editor.configure({app::MessageEditorLook::sfx,scheme},{});
        editor.resize(true,80,25);
        check(editor.replace_text(body,at)==app::MessageValidation::valid,"editor command fixture body");
    }

    EditorCommand send(std::string_view sequence) {
        auto command=EditorCommand::none;
        for(unsigned char byte:sequence)if(auto input=decoder.feed(byte))command=controls.input(*input);
        return command;
    }

    void escape() {
        send("\x1b");
        const auto key=decoder.idle();
        check(key.has_value(),"bare Escape resolves after the transport poll");
        controls.input(*key);
    }
};

void editor_command_checks(){
    struct CommandBinding {std::string_view sequence;EditorCommand command;};
    constexpr CommandBinding sfx_keys[]={
        {"\x1a",EditorCommand::save},{"\x01",EditorCommand::abort},{"\x11",EditorCommand::quote},
        {"\x13",EditorCommand::subject},{"\x0c",EditorCommand::help},{"\x1bOP",EditorCommand::help},
        {"\x1b[11~",EditorCommand::help},{"\x1b[[A",EditorCommand::help},{"\x1bS",EditorCommand::save},
        {"\x1b" "A",EditorCommand::abort},{"\x1bQ",EditorCommand::quote},{"\x1bT",EditorCommand::subject},
    };
    for(const auto& binding:sfx_keys){
        app::MessageEditorKeyDecoder decoder;
        std::optional<app::MessageEditorInput> event;
        for(unsigned char byte:binding.sequence)event=decoder.feed(byte);
        check(event && event->command==binding.command,"SFX shortcut decodes to its editor action");
    }
    struct TerminalBinding {std::string_view sequence;EditorKey key;};
    constexpr TerminalBinding terminal_keys[]={
        {"\x1b[A",EditorKey::up},{"\x1b[B",EditorKey::down},{"\x1b[C",EditorKey::right},{"\x1b[D",EditorKey::left},
        {"\x1b[H",EditorKey::home},{"\x1b[F",EditorKey::end},{"\x1b[2~",EditorKey::insert_mode},
        {"\x1b[3~",EditorKey::erase},{"\x1b[5~",EditorKey::page_up},{"\x1b[6~",EditorKey::page_down},
        {"\x1b" "E",EditorKey::resume},{"\r",EditorKey::enter},{"\x7f",EditorKey::backspace},
    };
    for(const auto& binding:terminal_keys){
        app::MessageEditorKeyDecoder decoder;
        std::optional<app::MessageEditorInput> event;
        for(unsigned char byte:binding.sequence)event=decoder.feed(byte);
        check(event && event->event && event->event->key==binding.key,"editor terminal key decodes to its editing event");
    }
    app::MessageEditorKeyDecoder escape;
    const auto prefix=escape.feed(27);
    const auto idle=escape.idle();
    check(!prefix && idle && idle->command==EditorCommand::actions,"bare Escape opens SFX Actions");
    constexpr CommandBinding line_keys[]={
        {"/S",EditorCommand::save},{"/A",EditorCommand::abort},{"/Q",EditorCommand::quote},
        {"/T",EditorCommand::subject},{"/L",EditorCommand::list},{"/?",EditorCommand::help},
        {"/DRAFT",EditorCommand::save_draft},{"/DELETEDRAFT",EditorCommand::delete_draft},{"/SPELL",EditorCommand::spell},
        {"/UPLOAD",EditorCommand::upload},{"/UL",EditorCommand::upload},{"/E",EditorCommand::edit_line},
        {"/I",EditorCommand::insert_line},{"/D",EditorCommand::delete_line},{"/D0",EditorCommand::invalid},
    };
    for(const auto& binding:line_keys)
        check(app::message_line_command(binding.sequence).command==binding.command,"slash command dispatches its documented action");
    check(app::message_line_command("/e2").number==2U && app::message_line_command("/i3").number==3U &&
          app::message_line_command("/d4").number==4U,"numbered slash edits are case-insensitive");

    EditorCommandFixture nano(app::MessageEditorControls::nano,"alpha\nbeta\n",2);
    constexpr CommandBinding nano_keys[]={
        {"\x07",EditorCommand::help},{"\x0f",EditorCommand::save},{"\x17",EditorCommand::find},
        {"\x14",EditorCommand::actions},{"\x18",EditorCommand::exit_editor},{"\x1bOP",EditorCommand::help},
    };
    for(const auto& binding:nano_keys)check(nano.send(binding.sequence)==binding.command,"Nano shortcut routes to its existing action");
    nano.send("\x01");check(nano.editor.position()==0,"Nano Ctrl+A reaches the start of the line");
    nano.send("\x05");check(nano.editor.position()==5,"Nano Ctrl+E reaches the end of the line");
    nano.send("\x0b");check(nano.editor.text()=="beta\n","Nano Ctrl+K cuts the current line");
    nano.send("\x15");check(nano.editor.text()=="alpha\nbeta\n","Nano Ctrl+U restores the cut line");
    nano.controls.find("beta");check(nano.editor.position()==6,"Nano Find moves to the matching text");

    constexpr auto vi=app::MessageEditorControls::vi;
    constexpr std::string_view phrases="  one two\nthree four\nfive six";
    struct Movement {std::string_view keys;std::size_t start,end;};
    constexpr Movement motions[]={
        {"h",3,2},{"j",2,12},{"k",12,2},{"l",2,3},{"0",4,0},{"^",4,2},{"$",2,8},
        {"w",2,6},{"b",6,2},{"e",2,4},{"gg",22,0},{"G",0,21},{"2G",0,10},
        {"3l",0,3},{"2$",0,19},{"2w",2,10},
        {"\x1b[A",12,2},{"\x1b[B",2,12},{"\x1b[C",2,3},{"\x1b[D",3,2},
        {"\x1b[H",4,0},{"\x1b[F",2,8},{"\x1b[5~",21,0},{"\x1b[6~",0,21},
    };
    for(const auto& motion:motions){
        EditorCommandFixture editor(vi,phrases,motion.start);
        editor.send(motion.keys);
        check(editor.editor.position()==motion.end && editor.editor.text()==phrases,"Vi navigation moves without editing text");
    }
    EditorCommandFixture wrapped(vi,std::string(160,'x'),0);
    wrapped.send("gj");check(wrapped.editor.position()==80,"Vi gj moves down one wrapped row");
    wrapped.send("gk");check(wrapped.editor.position()==0,"Vi gk moves up one wrapped row");

    struct Edit {std::string_view before,keys,after;std::size_t position;bool leave_insert;};
    constexpr Edit edits[]={
        {"  one\ntwo","iX","  oXne\ntwo",3,true},{"  one\ntwo","aX","  onXe\ntwo",3,true},
        {"  one\ntwo","IX","  Xone\ntwo",3,true},{"  one\ntwo","AX","  oneX\ntwo",3,true},
        {"  one\ntwo","oX","  one\nX\ntwo",3,true},{"  one\ntwo","OX","X\n  one\ntwo",3,true},
        {"one two","dw","two",0,false},{"one two","cwX","X two",0,true},
        {"one two","diw"," two",1,false},{"one two","ciwX","X two",1,true},
        {"one two","yiwP","oneone two",1,false},{"one two","ywp","oone ne two",0,false},
        {"one\ntwo\nthree","dd","two\nthree",0,false},{"one\ntwo\nthree","ccX","X\ntwo\nthree",0,true},
        {"one\ntwo\nthree","yyp","one\none\ntwo\nthree",0,false},
        {"one\ntwo\nthree","GyyggP","three\none\ntwo\nthree",0,false},
        {"one\ntwo\nthree","dG","one\n",4,false},{"one\ntwo\nthree","dgg","three",4,false},
        {"one two three four five six","2d2w","five six",0,false},{"one","2x","e",0,false},
        {"one two","vld.","two",0,false},{"one two","vllcX","X two",0,true},
        {"one\ntwo\nthree","VjyGP","one\ntwo\none\ntwo\nthree",0,false},
    };
    for(const auto& edit:edits){
        EditorCommandFixture editor(vi,edit.before,edit.position);
        editor.send(edit.keys);
        if(edit.leave_insert)editor.escape();
        if(editor.editor.text()!=edit.after)std::cerr<<"Vi input "<<edit.keys<<" produced ["<<editor.editor.text()<<"]\n";
        check(editor.editor.text()==edit.after,"Vi command produces the expected message body");
    }

    EditorCommandFixture history(vi,"one two");
    history.send("x");history.send("u");check(history.editor.text()=="one two","Vi undo restores deleted text");
    history.send("\x12");check(history.editor.text()=="ne two","Vi Ctrl+R redoes the deletion");
    history.send(".");check(history.editor.text()=="e two","Vi dot repeats the most recent change");
    EditorCommandFixture search(vi,"one two one two");
    check(search.send("/")==EditorCommand::find,"Vi slash opens Find");
    search.controls.find("two");check(search.editor.position()==4,"Vi Find reaches the first match");
    search.send("n");check(search.editor.position()==12,"Vi n moves to the next match");
    search.send("n");check(search.editor.position()==4,"Vi search wraps from the final match");
    search.send("N");check(search.editor.position()==12,"Vi N repeats the search backwards");
    check(search.send(":")==EditorCommand::ex_prompt && search.send("\x1bOP")==EditorCommand::help,
          "Vi colon and terminal F1 open their prompts");
    constexpr CommandBinding ex_keys[]={
        {"w",EditorCommand::save},{"wq",EditorCommand::save},{"send",EditorCommand::save},
        {"q",EditorCommand::quit_clean},{"q!",EditorCommand::discard_edits},{"menu",EditorCommand::actions},
        {"spell",EditorCommand::spell},{"help",EditorCommand::help},{"unknown",EditorCommand::none},
    };
    for(const auto& binding:ex_keys)
        check(search.controls.execute(binding.sequence)==binding.command,"Vi colon command dispatches its SFX action");
}
