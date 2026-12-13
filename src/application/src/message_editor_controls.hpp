
#pragma once
#include "sfx/application/message_editor.hpp"

namespace sfx::application {

class MessageControlKeys {
public:
    MessageControlKeys(MessageEditorState& editor,MessageEditorControls controls)
        :editor_(editor),controls_(controls){}
    MessageEditorCommand input(const MessageEditorInput&);
    MessageEditorCommand execute(std::string_view);
    void find(std::string);
private:
    enum class Mode { normal, insert, visual, visual_lines };
    struct Snapshot {std::string body;std::size_t at;};
    struct Motion {std::size_t at;bool inclusive{},linewise{};};
    struct VisualEdit {char action;std::size_t extent;bool linewise;};
    Snapshot snapshot() const;
    void push(std::vector<Snapshot>&,Snapshot);
    void restore(std::vector<Snapshot>&,std::vector<Snapshot>&);
    MessageEditorCommand nano(const MessageEditorInput&);
    MessageEditorCommand vi(const MessageEditorInput&);
    void set_mode(Mode);
    void update_visual();
    void remember_change(Snapshot);
    void perform(char,std::size_t,std::size_t,bool);
    std::optional<Motion> motion(char,unsigned,bool);
    void search(bool backwards);
    std::size_t line_start(std::size_t) const;
    std::size_t line_end(std::size_t) const;
    std::pair<std::size_t,std::size_t> lines(std::size_t,std::size_t) const;
    unsigned take_count();
    void reset_pending();

    MessageEditorState& editor_;
    MessageEditorControls controls_;
    Mode mode_{Mode::normal};
    std::size_t anchor_{};
    unsigned count_{},operator_count_{};
    char operation_{},prefix_{};
    std::string clipboard_,needle_;
    bool clipboard_lines_{},replaying_{};
    std::vector<Snapshot> undo_,redo_;
    std::optional<Snapshot> insertion_;
    std::optional<VisualEdit> visual_edit_,last_visual_edit_;
    std::vector<MessageEditorInput> keys_,last_change_;
};

} // namespace sfx::application

