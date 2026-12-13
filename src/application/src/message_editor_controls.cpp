
#include "message_editor_controls.hpp"
#include <algorithm>
#include <cstdlib>

namespace sfx::application {
namespace {
bool space(char c){return c==' ' || c=='\t' || c=='\n';}
unsigned word_class(char c){
    if(space(c))return 0;
    const auto ch=static_cast<unsigned char>(c);
    return (ch>='a' && ch<='z') || (ch>='A' && ch<='Z') ||
        (ch>='0' && ch<='9') || ch=='_' || ch>=128?1U:2U;
}
}
std::size_t MessageControlKeys::line_start(std::size_t at) const {
    if(!at)return 0;
    const auto previous=editor_.text().rfind('\n',at-1);
    return previous==std::string::npos?0:previous+1;
}
std::size_t MessageControlKeys::line_end(std::size_t at) const {
    const auto end=editor_.text().find('\n',at);
    return end==std::string::npos?editor_.text().size():end;
}
std::pair<std::size_t,std::size_t> MessageControlKeys::lines(std::size_t a,std::size_t b) const {
    return {line_start(std::min(a,b)),std::min(editor_.text().size(),line_end(std::max(a,b))+1)};
}
MessageControlKeys::Snapshot MessageControlKeys::snapshot() const {return {editor_.text(),editor_.position()};}
void MessageControlKeys::push(std::vector<Snapshot>& stack,Snapshot state){
    if(stack.size()==32)stack.erase(stack.begin());
    stack.push_back(std::move(state));
}
void MessageControlKeys::restore(std::vector<Snapshot>& from,std::vector<Snapshot>& to){
    if(from.empty())return;
    auto before=snapshot();
    auto& state=from.back();
    if(editor_.replace_text(state.body,state.at)!=MessageValidation::valid)return;
    from.pop_back();
    push(to,std::move(before));
}
void MessageControlKeys::remember_change(Snapshot before){
    if(before.body==editor_.text())return;
    push(undo_,std::move(before));
    redo_.clear();
    if(!replaying_){last_change_=keys_;last_visual_edit_=visual_edit_;}
}
void MessageControlKeys::set_mode(Mode mode){
    mode_=mode;
    switch(mode){
    case Mode::normal:editor_.editor_mode("NORMAL");break;
    case Mode::insert:editor_.editor_mode("INSERT");break;
    case Mode::visual:editor_.editor_mode("VISUAL");break;
    case Mode::visual_lines:editor_.editor_mode("VISUAL LINE");break;
    }
    update_visual();
}
void MessageControlKeys::update_visual(){
    if(mode_==Mode::visual)
        editor_.highlight(std::make_pair(std::min(anchor_,editor_.position()),
            std::min(editor_.text().size(),std::max(anchor_,editor_.position())+1)));
    else if(mode_==Mode::visual_lines)editor_.highlight(lines(anchor_,editor_.position()));
    else editor_.highlight({});
}
unsigned MessageControlKeys::take_count(){
    const auto value=count_?count_:1;
    count_=0;
    return value;
}
void MessageControlKeys::reset_pending(){count_=0;operation_=0;prefix_=0;operator_count_=0;keys_.clear();visual_edit_.reset();}

std::optional<MessageControlKeys::Motion> MessageControlKeys::motion(char command,unsigned repeat,bool screen_line){
    const auto& body=editor_.text();
    auto at=editor_.position();
    const auto column=at-line_start(at);
    switch(command){
    case 'h':return Motion{std::max(line_start(at),at-std::min<std::size_t>(at,repeat))};
    case 'l':return Motion{std::min(line_end(at),at+repeat)};
    case '0':return Motion{line_start(at)};
    case '^':{
        const auto end=line_end(at);
        at=line_start(at);
        while(at<end && space(body[at]))++at;
        return Motion{at};
    }
    case '$':{
        for(unsigned i=1;i<repeat && line_end(at)<body.size();++i)at=line_end(at)+1;
        return Motion{line_end(at)};
    }
    case 'G':{
        if(repeat==0)return Motion{line_start(body.size()-(body.size() && body.back()=='\n')),false,true};
        at=0;
        for(unsigned i=1;i<repeat && line_end(at)<body.size();++i)at=line_end(at)+1;
        return Motion{at,false,true};
    }
    case 'j':case 'k':{
        if(screen_line){
            std::vector<std::pair<std::size_t,std::size_t>> rows;
            for(std::size_t start=0;;){
                const auto end=line_end(start);
                for(const auto& row:wrap_message_line(std::string_view(body).substr(start,end-start),kMessageCompositionColumns))
                    rows.emplace_back(start+row.source_begin,start+row.source_begin+row.source_size);
                if(end==body.size())break;
                start=end+1;
            }
            if(rows.empty())return Motion{0};
            const auto it=std::upper_bound(rows.begin(),rows.end(),at,[](auto pos,const auto& row){return pos<row.first;});
            const auto index=static_cast<std::size_t>(it-rows.begin()-1);
            const auto next=command=='j'?std::min(rows.size()-1,index+repeat):index-std::min<std::size_t>(index,repeat);
            return Motion{std::min(rows[next].second,rows[next].first+at-rows[index].first)};
        }
        at=line_start(at);
        for(unsigned i=0;i<repeat;++i){
            if(command=='k'){if(at==0)break;at=line_start(at-1);}
            else{const auto end=line_end(at);if(end==body.size())break;at=end+1;}
        }
        return Motion{std::min(line_end(at),at+column),false,true};
    }
    case 'w':case 'b':case 'e':
        for(unsigned i=0;i<repeat;++i){
            if(command=='b'){
                if(!at)break;
                --at;
                while(at && space(body[at]))--at;
                while(at && word_class(body[at-1])==word_class(body[at]))--at;
            }else if(command=='w'){
                if(at>=body.size())break;
                const auto kind=word_class(body[at]);
                while(at<body.size() && word_class(body[at])==kind)++at;
                while(at<body.size() && space(body[at]))++at;
            }else{
                if(at+1>=body.size())break;
                ++at;
                while(at<body.size() && space(body[at]))++at;
                while(at+1<body.size() && word_class(body[at+1])==word_class(body[at]))++at;
            }
        }
        return Motion{at,command=='e',false};
    default:return {};
    }
}
void MessageControlKeys::perform(char action,std::size_t first,std::size_t end,bool whole_lines){
    if(first>=end && action!='c')return;
    auto before=snapshot();
    clipboard_=editor_.text().substr(first,end-first);
    clipboard_lines_=whole_lines;
    if(clipboard_lines_ && !clipboard_.empty() && clipboard_.back()!='\n')clipboard_+='\n';
    if(action=='y'){editor_.move_to(first);return;}
    const auto replacement=whole_lines && action=='c'?std::string_view{"\n"}:std::string_view{};
    if(editor_.replace_range(first,end,replacement,first)!=MessageValidation::valid){
        editor_.notice("Edit exceeds the message limit.");return;
    }
    if(action=='c'){insertion_=std::move(before);set_mode(Mode::insert);}
    else remember_change(std::move(before));
}
void MessageControlKeys::search(bool backwards){
    const auto& text=editor_.text();
    if(needle_.empty())return;
    const auto at=editor_.position();
    auto result=backwards?(at?text.rfind(needle_,at-1):text.rfind(needle_)):text.find(needle_,std::min(at+1,text.size()));
    if(result==std::string::npos)result=backwards?text.rfind(needle_):text.find(needle_);
    if(result==std::string::npos)editor_.notice("Text not found.");
    else editor_.move_to(result);
    update_visual();
}
void MessageControlKeys::find(std::string needle){
    if(!needle.empty())needle_=std::move(needle);
    search(false);
}
MessageEditorCommand MessageControlKeys::execute(std::string_view value){
    using Cmd=MessageEditorCommand;
    if(value=="w" || value=="wq" || value=="send")return Cmd::save;
    if(value=="q")return Cmd::quit_clean;
    if(value=="q!")return Cmd::discard_edits;
    if(value=="menu")return Cmd::actions;
    if(value=="spell")return Cmd::spell;
    if(value=="help")return Cmd::help;
    if(!value.empty())editor_.notice("Unknown command. Use :menu or F1 for Help.");
    return Cmd::none;
}
MessageEditorCommand MessageControlKeys::input(const MessageEditorInput& key){
    editor_.notice({});
    return controls_==MessageEditorControls::vi?vi(key):nano(key);
}
MessageEditorCommand MessageControlKeys::nano(const MessageEditorInput& key){
    using Cmd=MessageEditorCommand;
    switch(key.control){
    case 1:editor_.apply({MessageEditorKey::home,0});return Cmd::none;
    case 5:editor_.apply({MessageEditorKey::end,0});return Cmd::none;
    case 7:return Cmd::help;
    case 15:return Cmd::save;
    case 20:return Cmd::actions;
    case 23:return Cmd::find;
    case 24:return Cmd::exit_editor;
    case 11:{
        const auto range=lines(editor_.position(),editor_.position());
        clipboard_=editor_.text().substr(range.first,range.second-range.first);
        editor_.replace_range(range.first,range.second,{},range.first);
        return Cmd::none;
    }
    case 21:if(editor_.insert_data(clipboard_)!=MessageValidation::valid)editor_.notice("Paste exceeds the message limit.");return Cmd::none;
    default:break;
    }
    if(key.event){
        if(editor_.apply(*key.event)!=MessageValidation::valid)editor_.notice("Edit exceeds the message limit.");
        return Cmd::none;
    }
    if(key.command==Cmd::help || key.command==Cmd::actions)return key.command;
    return Cmd::none;
}
MessageEditorCommand MessageControlKeys::vi(const MessageEditorInput& key){
    using Cmd=MessageEditorCommand;
    if(key.command==Cmd::help && key.control==0)return Cmd::help;
    if(mode_==Mode::insert){
        keys_.push_back(key);
        if(key.command==Cmd::actions || (key.event && key.event->key==MessageEditorKey::resume)){
            if(editor_.position()>line_start(editor_.position()))editor_.move_to(editor_.position()-1);
            set_mode(Mode::normal);
            if(insertion_)remember_change(std::move(*insertion_));
            insertion_.reset();reset_pending();return Cmd::none;
        }
        if(!key.event)return Cmd::none;
        const auto event=*key.event;
        const auto at=editor_.position();
        MessageValidation result=MessageValidation::valid;
        if(event.key==MessageEditorKey::text){
            if(event.byte=='\t')result=editor_.insert_data(std::string(8-(at-line_start(at))%8,' '));
            else result=editor_.insert_data(std::string(1,static_cast<char>(event.byte)));
        }else if(event.key==MessageEditorKey::enter)result=editor_.insert_data("\n");
        else if(event.key==MessageEditorKey::backspace && at)result=editor_.replace_range(at-1,at,{},at-1);
        else if(event.key==MessageEditorKey::erase && at<editor_.text().size())result=editor_.replace_range(at,at+1,{},at);
        else if(event.key==MessageEditorKey::left || event.key==MessageEditorKey::right || event.key==MessageEditorKey::up ||
            event.key==MessageEditorKey::down || event.key==MessageEditorKey::home || event.key==MessageEditorKey::end){
            constexpr char directions[]={'h','l','k','j','0','$'};
            const auto move=motion(directions[static_cast<unsigned>(event.key)-static_cast<unsigned>(MessageEditorKey::left)],1,false);
            if(move)editor_.move_to(move->at);
        }
        if(result!=MessageValidation::valid)editor_.notice("Edit exceeds the message limit.");
        return Cmd::none;
    }
    if(key.command==Cmd::actions || (key.event && key.event->key==MessageEditorKey::resume)){
        reset_pending();set_mode(Mode::normal);return Cmd::none;
    }
    if(key.control==18){restore(redo_,undo_);reset_pending();return Cmd::none;}
    if(!key.event)return Cmd::none;
    char c{};
    const auto e=*key.event;
    switch(e.key){
    case MessageEditorKey::text:c=static_cast<char>(e.byte);break;
    case MessageEditorKey::left:c='h';break;case MessageEditorKey::right:c='l';break;
    case MessageEditorKey::up:c='k';break;case MessageEditorKey::down:c='j';break;
    case MessageEditorKey::home:c='0';break;case MessageEditorKey::end:c='$';break;
    case MessageEditorKey::page_up:c='k';count_=editor_.body_rows();break;
    case MessageEditorKey::page_down:c='j';count_=editor_.body_rows();break;
    default:return Cmd::none;
    }
    keys_.push_back(key);
    if(c>='0' && c<='9' && (c!='0' || count_)){
        count_=std::min(4096U,count_*10+static_cast<unsigned>(c-'0'));return Cmd::none;
    }
    const bool visual=mode_==Mode::visual || mode_==Mode::visual_lines;
    if(c=='d' || c=='c' || c=='y'){
        if(visual){
            const bool whole=mode_==Mode::visual_lines;
            const auto at=editor_.position();
            const auto range=whole?lines(anchor_,at):std::make_pair(std::min(anchor_,at),std::min(editor_.text().size(),std::max(anchor_,at)+1));
            reset_pending();
            if(c!='y' && range.first<range.second){
                const auto selected=std::string_view(editor_.text()).substr(range.first,range.second-range.first);
                const auto extent=whole?static_cast<std::size_t>(std::count(selected.begin(),selected.end(),'\n'))+(selected.back()!='\n'):selected.size();
                visual_edit_=VisualEdit{c,extent,whole};
            }
            set_mode(Mode::normal);perform(c,range.first,range.second,whole);
            if(mode_!=Mode::insert)reset_pending();
            return Cmd::none;
        }
        if(!operation_){operation_=c;operator_count_=count_;count_=0;return Cmd::none;}
        if(operation_==c){
            const auto count=std::min(4096U,std::max(1U,operator_count_)*take_count());
            const auto last=motion('j',count-1,false)->at;
            const auto range=lines(editor_.position(),last);
            perform(c,range.first,range.second,true);
            if(mode_!=Mode::insert)reset_pending();
            return Cmd::none;
        }
    }
    if((c=='g' && prefix_!='g') || (c=='i' && operation_)){prefix_=c;return Cmd::none;}
    if(operation_){
        const auto at=editor_.position();
        const bool counted=operator_count_ || count_;
        const auto count=std::min(4096U,std::max(1U,operator_count_)*take_count());
        if(prefix_=='i' && c=='w' && at<editor_.text().size()){
            std::size_t first=at,end=at;
            const auto kind=word_class(editor_.text()[at]);
            while(first && word_class(editor_.text()[first-1])==kind)--first;
            while(end<editor_.text().size() && word_class(editor_.text()[end])==kind)++end;
            perform(operation_,first,end,false);
        }else{
            const auto target=c=='g' && prefix_=='g'?motion('G',count,false):
                motion(c=='w' && count==1 && operation_=='c'?'e':c,c=='G' && !counted?0:count,prefix_=='g');
            if(target){
                const auto range=target->linewise?lines(at,target->at):std::make_pair(std::min(at,target->at),
                    std::min(editor_.text().size(),std::max(at,target->at)+(target->inclusive?1:0)));
                perform(operation_,range.first,range.second,target->linewise);
            }
        }
        if(mode_!=Mode::insert)reset_pending();
        return Cmd::none;
    }
    if(const auto target=c=='g' && prefix_=='g'?motion('G',count_?count_:1,false):
        motion(c,c=='G'?count_:(count_?count_:1),prefix_=='g')){
        auto at=target->at;
        if(c=='$' && at>line_start(at))--at;
        editor_.move_to(at);update_visual();reset_pending();
        return Cmd::none;
    }
    if(c=='v' || c=='V'){
        if(visual)set_mode(Mode::normal);
        else{anchor_=editor_.position();set_mode(c=='v'?Mode::visual:Mode::visual_lines);}
        reset_pending();return Cmd::none;
    }
    if(c=='i' || c=='a' || c=='I' || c=='A' || c=='o' || c=='O'){
        insertion_=snapshot();
        auto at=editor_.position();
        if(c=='A')at=line_end(at);
        if(c=='I')at=motion('^',1,false)->at;
        if(c=='a')at=std::min(line_end(at),at+1);
        if(c=='o' || c=='O'){
            at=c=='o'?line_end(at):line_start(at);
            if(editor_.replace_range(at,at,"\n",at+(c=='o'?1:0))!=MessageValidation::valid){
                insertion_.reset();editor_.notice("Line limit reached.");reset_pending();return Cmd::none;
            }
            at=editor_.position();
        }
        editor_.move_to(at);set_mode(Mode::insert);return Cmd::none;
    }
    if(c=='x')perform('d',editor_.position(),std::min(line_end(editor_.position()),editor_.position()+take_count()),false);
    if((c=='p' || c=='P') && !clipboard_.empty()){
        auto before=snapshot();
        std::size_t at=before.at;
        if(clipboard_lines_)at=c=='P'?line_start(at):std::min(editor_.text().size(),line_end(at)+1);
        else if(c=='p')at=std::min(line_end(at),at+1);
        std::string content;
        const auto repeat=take_count();
        if(clipboard_.size()<=kMessageBodyBytes/repeat){
            if(clipboard_lines_ && at && at==editor_.text().size() && editor_.text().back()!='\n')content+='\n';
            for(unsigned i=0;i<repeat;++i)content+=clipboard_;
            if(editor_.replace_range(at,at,content,at)!=MessageValidation::valid)editor_.notice("Paste exceeds the message limit.");
            else remember_change(std::move(before));
        }
    }
    if(c=='u')restore(undo_,redo_);
    if(c=='.' && !replaying_){
        const auto last=last_change_;
        reset_pending();
        replaying_=true;
        if(last_visual_edit_){
            const auto edit=*last_visual_edit_;
            const auto at=editor_.position();
            if(edit.linewise){
                const auto last_line=motion('j',static_cast<unsigned>(edit.extent-1),false)->at;
                const auto range=lines(at,last_line);
                perform(edit.action,range.first,range.second,true);
            }else perform(edit.action,at,std::min(editor_.text().size(),at+edit.extent),false);
        }
        for(const auto& event:last)vi(event);
        replaying_=false;
    }
    if(c=='n' || c=='N')search(c=='N');
    reset_pending();
    if(c=='/')return Cmd::find;
    if(c==':')return Cmd::ex_prompt;
    return Cmd::none;
}
} // namespace sfx::application

