#pragma once
#include "sfx/application/message.hpp"

namespace sfx::application {
enum class MessageEditorCommand : std::uint8_t { none, save, abort, quote, subject, help, list, edit_line, delete_line, insert_line, invalid, actions, upload, save_draft, save_draft_exit, delete_draft, spell, exit_editor, discard_edits, quit_clean, find, ex_prompt };
struct MessageLineCommand { MessageEditorCommand command{}; std::optional<std::size_t> number; };
// Live submission only. Replacement/quote/paste text never passes this decoder.
MessageLineCommand message_line_command(std::string_view live_line);
enum class MessageEditorKey : std::uint8_t { text, enter, backspace, erase, left, right, up, down, home, end, page_up, page_down, insert_mode, resume };
struct MessageEditorEvent { MessageEditorKey key{MessageEditorKey::text}; unsigned char byte{}; };
struct MessageEditorInput {
    std::optional<MessageEditorEvent> event;
    MessageEditorCommand command{MessageEditorCommand::none};
    unsigned char control{};
};
// Bounded live-key decoder. Unknown escape sequences never fall through as body
// text or control shortcuts. A bare ESC resolves only at a transport idle poll.
class MessageEditorKeyDecoder final {
public:
    std::optional<MessageEditorInput> feed(unsigned char);
    std::optional<MessageEditorInput> idle();
    void reset() noexcept;
private:
    std::string sequence_;
    bool lf_after_cr_{},string_escape_{},string_tail_{},discard_sequence_{};
};
struct MessageEditorScreen {
    std::vector<std::string> rows;
    std::size_t cursor_row{},cursor_column{};
    void clear(){rows.clear();cursor_row=cursor_column=0;}
};
class MessageEditorState final {
public:
    explicit MessageEditorState(std::uint32_t maximum_lines):draft_(maximum_lines){}
    MessageDraft& draft() noexcept {return draft_;}
    const MessageDraft& draft() const noexcept {return draft_;}
    void configure(MessageEditorPreferences, std::string time_left, MessageKind = MessageKind::public_echo);
    void resize(bool ansi,unsigned columns,unsigned rows) noexcept;
    const std::string& text() const noexcept;
    std::size_t position() const noexcept;
    MessageValidation replace_text(std::string_view,std::size_t);
    MessageValidation replace_range(std::size_t,std::size_t,std::string_view,std::size_t);
    void move_to(std::size_t);
    void editor_mode(std::string mode) { mode_=std::move(mode); }
    void notice(std::string text);
    void highlight(std::optional<std::pair<std::size_t,std::size_t>> range) { highlight_=range; }
    MessageValidation apply(MessageEditorEvent);
    MessageValidation insert_data(std::string_view); // never interprets commands
    MessageValidation quote(const std::vector<std::string>&,const std::vector<std::size_t>&);
    void finish_line_edit();
    std::size_t cursor_offset() const noexcept {return cursor_;}
    std::size_t cursor_row() const noexcept;
    std::size_t cursor_column() const noexcept;
    std::size_t top_row() const noexcept {return top_;}
    unsigned body_rows() const noexcept {return rows_-header_rows()-(nano_layout() || notice_above_divider()?3U:2U);}
    bool full_screen() const noexcept {return full_screen_;}
    bool inserting() const noexcept {return inserting_;}
    // ANSI frame owns fixed controls; bodies/labels are safe CP437 data only.
    std::string frame(std::string_view to,std::string_view from) const;
    std::string update_frame(std::string_view to,std::string_view from,MessageEditorScreen&) const;
private:
    bool nano_layout() const noexcept {return preferences_.controls==MessageEditorControls::nano;}
    bool vi_layout() const noexcept {return preferences_.controls==MessageEditorControls::vi;}
    bool mystic_layout() const noexcept {
        return preferences_.controls==MessageEditorControls::sfx && preferences_.look==MessageEditorLook::mystic;
    }
    bool ice_frame() const noexcept {return preferences_.look==MessageEditorLook::ice && rows_>=24;}
    bool notice_above_divider() const noexcept {
        return !nano_layout() && !vi_layout() && !notice_.empty() &&
            (preferences_.look==MessageEditorLook::sfx || ice_frame() || mystic_layout());
    }
    void reveal() noexcept;
    void vertical(std::int64_t rows) noexcept;
    std::size_t offset(std::size_t row,std::size_t column) const noexcept;
    unsigned header_rows() const noexcept;
    std::size_t display_position(std::size_t) const;
    MessageDraft draft_;
    MessageEditorPreferences preferences_;
    MessageKind message_kind_{MessageKind::public_echo};
    std::optional<std::string> logical_;
    std::size_t logical_cursor_{};
    std::optional<std::pair<std::size_t,std::size_t>> highlight_;
    std::string mode_,time_left_,notice_;
    std::size_t cursor_{},top_{},preferred_column_{};
    unsigned rows_{24};
    bool full_screen_{true},inserting_{true},configured_{};
};
} // namespace sfx::application
