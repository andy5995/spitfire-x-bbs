
struct TaglineChoice { bool ready{}, disconnected{}; std::string tagline; };
TaglineChoice choose_tagline(const MessageComposePorts& p,MessageEditorState& editor,MessageEditorKeyDecoder& keys){
    if(!p.editor_asset)return {true,false,{}};
    const auto data=p.editor_asset("taglines.txt",96*1024);
    std::vector<std::string> rows;
    std::string_view tail=data;
    while(!tail.empty() && rows.size()<1024){
        const auto end=tail.find('\n');
        auto line=tail.substr(0,end);
        if(!line.empty() && line.back()=='\r')line.remove_suffix(1);
        if(!line.empty() && line.size()<=kMessageCompositionColumns-4 &&
            std::any_of(line.begin(),line.end(),[](char c){return c!=' ';}) &&
            std::none_of(line.begin(),line.end(),[](unsigned char c){return c<32 || c==127;}))
            rows.emplace_back(line);
        if(end==tail.npos)break;
        tail.remove_prefix(end+1);
    }
    if(rows.empty())return {true,false,{}};
    for(;;){
        const auto answer=p.terminal.read_key({"message.tagline.add","Add a tagline [y/N]? ",{'Y','N'},'N'});
        if(!answer.has_key())return {false,answer.outcome==TerminalOutcome::disconnected,{}};
        if(answer.key=='N')return {true,false,{}};
        if(!editor.full_screen()){
            const auto shown=std::min<std::size_t>(rows.size(),15);
            for(std::size_t n=0;n<shown;++n)if(!say(p,std::to_string(n+1)+". "+rows[n]))return {};
            const auto choice=p.terminal.read_visible({"message.tagline.plain","Tagline number, R random, or Q to return: ",5,EmptyInputPolicy::use_default,{}});
            if(choice.outcome==TerminalOutcome::disconnected)return {false,true,{}};
            if(choice.value=="R" || choice.value=="r"){
                const auto sample=p.operation();
                const auto index=(static_cast<unsigned>(sample.bytes[0])*256+sample.bytes[1])%rows.size();
                if(!say(p,rows[index]))return {};
                const auto use=p.terminal.read_key({"message.tagline.random","Use this tagline and send [y/N]? ",{'Y','N'},'N'});
                if(use.key=='Y')return {true,false,rows[index]};
                if(use.outcome==TerminalOutcome::disconnected)return {false,true,{}};
            }else if(const auto index=number(choice.value);index && *index<=shown)return {true,false,rows[*index-1]};
            continue;
        }
        std::size_t selected{},top{};
        std::vector<std::string> previous;
        unsigned previous_height{};
        keys.reset();
        for(;;){
            const auto size=p.dimensions();
            const auto height=std::min(std::clamp(size.rows,12U,200U)-5,18U);
            if(selected<top)top=selected;
            if(selected>=top+height)top=selected-height+1;
            std::vector<std::string> frame;
            frame.push_back(system_menu_text(">>>> TAGLINES <<<<",true));
            for(std::size_t n=0;n<height;++n){
                const auto index=top+n;
                auto line=index<rows.size()?rows[index]:std::string{};
                line.resize(79,' ');
                frame.push_back((selected==index?std::string("\x1b[0;30;47m"):"\x1b[0;37;40m")+line);
            }
            frame.push_back("\x1b[0;37;40mUp/Down  PgUp/PgDn  Home/End  F/L  R Random  Enter Select & Send  Esc/Q");
            std::string output;
            if(previous_height!=height || previous.empty())output="\x1b[2J";
            for(std::size_t n=0;n<frame.size();++n){
                if(previous_height!=height || n>=previous.size() || previous[n]!=frame[n])
                    output+="\x1b["+std::to_string(n+1)+";1H\x1b[0m\x1b[2K"+frame[n];
            }
            if(!output.empty() && !p.write(output+"\x1b[0m"))return {};
            previous=std::move(frame);previous_height=height;
            const auto byte=p.byte();
            const auto input=byte.outcome==TerminalOutcome::timed_out?keys.idle():
                byte.byte?keys.feed(*byte.byte):std::optional<MessageEditorInput>{};
            if(!input){
                if(!byte.byte && byte.outcome!=TerminalOutcome::timed_out)return {false,byte.outcome==TerminalOutcome::disconnected,{}};
                continue;
            }
            if(input->command==MessageEditorCommand::actions)break;
            if(!input->event)continue;
            const auto event=*input->event;
            switch(event.key){
            case MessageEditorKey::up:if(selected)--selected;break;
            case MessageEditorKey::down:selected=std::min(selected+1,rows.size()-1);break;
            case MessageEditorKey::page_up:selected-=std::min(selected,static_cast<std::size_t>(height));break;
            case MessageEditorKey::page_down:selected=std::min(selected+height,rows.size()-1);break;
            case MessageEditorKey::home:selected=0;break;
            case MessageEditorKey::end:selected=rows.size()-1;break;
            case MessageEditorKey::enter:
                if(p.accepted_key)p.accepted_key(event.byte=='\r');
                return {true,false,rows[selected]};
            case MessageEditorKey::text:
                if(event.byte=='Q' || event.byte=='q'){keys.reset();goto leave_list;}
                if(event.byte=='F' || event.byte=='f')selected=0;
                if(event.byte=='L' || event.byte=='l')selected=rows.size()-1;
                if(event.byte=='R' || event.byte=='r'){
                    const auto sample=p.operation();
                    selected=(static_cast<unsigned>(sample.bytes[0])*256+sample.bytes[1])%rows.size();
                }
                break;
            default:break;
            }
        }
        leave_list:
        if(!p.write("\x1b[0m\r\n"))return {};
    }
}

bool spell_letter(char c){return (c>='A' && c<='Z') || (c>='a' && c<='z');}
char spell_lower(char c){return c>='A' && c<='Z'?static_cast<char>(c+32):c;}
std::string spell_fold(std::string_view text){
    std::string lower(text);std::transform(lower.begin(),lower.end(),lower.begin(),spell_lower);return lower;
}
std::optional<std::pair<std::size_t,std::size_t>> next_misspelled(std::string_view text,std::size_t start,
    const std::unordered_set<std::string>& dictionary){
    std::size_t row=start==0?0:text.rfind('\n',start-1);
    row=row==text.npos?0:row==0 && start==0?0:row+1;
    while(row<text.size()){
        const auto line_end=text.find('\n',row);
        const auto end=line_end==text.npos?text.size():line_end;
        const auto content=text.substr(row,end-row);
        const auto quote=content.find('>');
        if(quote!=content.npos && quote<=12 && std::all_of(content.begin(),content.begin()+quote,[](char c){
            return spell_letter(c) || c==' ' || (c>='0' && c<='9');
        })){row=end+1;continue;}
        for(std::size_t at=std::max(row,start);at<end;){
            while(at<end && (text[at]==' ' || text[at]=='\t'))++at;
            const auto token_start=at;
            while(at<end && text[at]!=' ' && text[at]!='\t')++at;
            const auto token=text.substr(token_start,at-token_start);
            if(token.find('@')!=token.npos || token.find("://")!=token.npos ||
                token.find("www.")!=token.npos || token.find("mailto:")!=token.npos ||
                std::any_of(token.begin(),token.end(),[](unsigned char c){return c>=128 || (c>='0' && c<='9');}))continue;
            for(std::size_t n=0;n<token.size();){
                if(!spell_letter(token[n])){++n;continue;}
                const auto first=n++;
                while(n<token.size() && (spell_letter(token[n]) ||
                    (token[n]=='\'' && n+1<token.size() && spell_letter(token[n+1]))))++n;
                const auto word=token.substr(first,n-first);
                if(word.size()>1 && word.size()<=32 && !dictionary.count(spell_fold(word)))
                    return std::make_pair(token_start+first,token_start+n);
            }
        }
        row=end+1;
    }
    return {};
}
std::optional<std::string> best_spelling(std::string_view word,const std::unordered_set<std::string>& dictionary){
    const auto lower=spell_fold(word);
    std::string pick;
    std::size_t common{};
    const auto consider=[&](std::string candidate){
        if(candidate==lower || !dictionary.count(candidate))return;
        const auto matched=std::mismatch(lower.begin(),lower.end(),candidate.begin(),candidate.end());
        const auto prefix=static_cast<std::size_t>(matched.first-lower.begin());
        if(pick.empty() || prefix>common || (prefix==common && candidate<pick)){common=prefix;pick=std::move(candidate);}
    };
    for(std::size_t at=0;at<=lower.size();++at){
        if(at<lower.size()){
            auto candidate=lower;
            candidate.erase(at,1);consider(std::move(candidate));
            if(at+1<lower.size()){
                candidate=lower;std::swap(candidate[at],candidate[at+1]);consider(std::move(candidate));
            }
        }
        for(char letter='a';letter<='z';++letter){
            auto candidate=lower;candidate.insert(at,1,letter);consider(std::move(candidate));
            if(at<lower.size()){
                candidate=lower;candidate[at]=letter;consider(std::move(candidate));
            }
        }
    }
    if(pick.empty())return {};
    if(std::all_of(word.begin(),word.end(),[](char c){return c<'a' || c>'z';})){
        for(auto& c:pick)if(c>='a' && c<='z')c=static_cast<char>(c-32);
    }else if(word.front()>='A' && word.front()<='Z')pick.front()=static_cast<char>(pick.front()-32);
    return pick;
}
TerminalOutcome check_spelling(const MessageComposePorts& p,MessageEditorState& editor,
    MessageEditorKeyDecoder& keys,std::string_view to,std::string_view from){
    const auto source=p.editor_asset?p.editor_asset("spelling-us.txt",2*1024*1024):std::string{};
    std::unordered_set<std::string> dictionary;
    std::string_view tail=source;
    while(!tail.empty()){
        const auto end=tail.find('\n');
        auto word=tail.substr(0,end);
        if(!word.empty()&&word.back()=='\r')word.remove_suffix(1);
        if(!word.empty()&&word.size()<=32)dictionary.emplace(word);
        if(end==tail.npos)break;
        tail.remove_prefix(end+1);
    }
    if(dictionary.empty())return say(p,"The U.S. English dictionary is unavailable.")?TerminalOutcome::completed:TerminalOutcome::output_failure;
    struct Restore {
        MessageEditorState& state;
        ~Restore(){state.highlight({});state.notice({});}
    } restore{editor};
    std::size_t from_offset{};
    MessageEditorScreen review;
    while(const auto word=next_misspelled(editor.text(),from_offset,dictionary)){
        auto const [first,last]=*word;
        const std::string found=editor.text().substr(first,last-first);
        const auto suggestion=best_spelling(found,dictionary);
        const auto footer=(suggestion?suggestion->substr(0,20)+" [R] Replace":std::string("No suggestion"))+
            "  [E] Edit Word  [Enter] Skip  [Esc] Done";
        editor.move_to(first);editor.highlight(*word);editor.notice(footer);
        char action{};
        if(!editor.full_screen()){
            if(!say(p,"Check spelling: "+found))return TerminalOutcome::output_failure;
            const auto answer=p.terminal.read_key({"message.spell.action",footer,{'R','E','S','Q'},'S'});
            if(!answer.has_key())return answer.outcome==TerminalOutcome::cancelled?TerminalOutcome::completed:answer.outcome;
            action=*answer.key;
        }else{
            const auto frame=editor.update_frame(to,from,review);
            if(!frame.empty() && !p.write(frame))return TerminalOutcome::output_failure;
            for(;;){
                const auto byte=p.byte();
                const auto result=byte.outcome==TerminalOutcome::timed_out?keys.idle():
                    byte.byte?keys.feed(*byte.byte):std::optional<MessageEditorInput>{};
                if(!result){
                    if(byte.byte || byte.outcome==TerminalOutcome::timed_out)continue;
                    return byte.outcome;
                }
                if(result->command==MessageEditorCommand::actions)return TerminalOutcome::completed;
                if(result->command==MessageEditorCommand::help){
                    editor.notice("R accepts the suggestion. E edits the word. Enter skips. Esc returns.");
                    if(!p.write(editor.update_frame(to,from,review)))return TerminalOutcome::output_failure;
                }
                if(!result->event)continue;
                const auto event=*result->event;
                if(event.key==MessageEditorKey::enter){action='S';if(p.accepted_key)p.accepted_key(event.byte=='\r');break;}
                if(event.key==MessageEditorKey::text){
                    const auto letter=spell_lower(static_cast<char>(event.byte));
                    if(letter=='e' || (letter=='r' && suggestion)){action=letter=='e'?'E':'R';break;}
                }
            }
        }
        if(action=='Q')return TerminalOutcome::completed;
        std::optional<std::string> replacement;
        if(action=='R')replacement=suggestion;
        if(action=='E'){
            if(editor.full_screen() && !p.write("\x1b[0m\r\n"))return TerminalOutcome::output_failure;
            const auto entry=p.terminal.read_visible({"message.spell.replacement","Replacement (Escape skips): ",64,EmptyInputPolicy::use_default,found});
            if(entry.outcome==TerminalOutcome::disconnected)return entry.outcome;
            if(entry.has_value() && !entry.value.empty())replacement=entry.value;
            review.clear();
        }
        if(replacement){
            const auto after=first+replacement->size();
            if(editor.replace_range(first,last,*replacement,after)==MessageValidation::valid){from_offset=after;continue;}
            if(!say(p,"Replacement exceeds the message limit."))return TerminalOutcome::output_failure;
            review.clear();
        }
        from_offset=last;
    }
    return say(p,"Spell check complete.")?TerminalOutcome::completed:TerminalOutcome::output_failure;
}

