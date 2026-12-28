# GreenPad AI Chat Feature: Design Study

- Status: under study (implementation not started)
- Target: GreenPad (extending it to GreenStar will be considered in the future)

## 1. Purpose and Overview

Add a chat box to GreenPad where the user can talk with an AI about the file being edited, give
instructions, and have it work on the contents (suggest, insert, replace and so on). The design is
generic so that the user can choose the AI service, and at least GitHub Copilot and Claude Code
must be available.

This document summarizes the results of studying the implementation approach. The implementation
itself has not been started.

## 2. Overall Architecture

```
+------------------------------------------------------------------+
|                         GpMain (GreenPad)                        |
|                                                                  |
|  +---------------------+        +-----------------------------+  |
|  | EwEdit (editor)     |<------>| EditorAgent (facade)        |  |
|  |  - getDoc()         |        |  - GetSelection()           |  |
|  |  - getView()        |        |  - GetFullText()            |  |
|  |  - getCursor()      |        |  - ApplyEdit(Command)       |  |
|  +---------------------+        +--------------+--------------+  |
|                                                |                 |
|  +---------------------+        +--------------v--------------+  |
|  | ChatPane (new UI)   |<------>| ChatController              |  |
|  |  - input / history  |        |  - builds prompts           |  |
|  +---------------------+        |  - parses responses and     |  |
|                                 |    applies diffs            |  |
|                                 +--------------+--------------+  |
|                                                |                 |
|                                 +--------------v--------------+  |
|                                 | IAiProvider (abstract IF)   |  |
|                                 +-----+----------------+------+  |
|                                       |                |         |
|                    +------------------v--+  +---------v--------+ |
|                    | HttpAiProvider      |  | ProcessAiProvider| |
|                    | (OpenAI/Azure etc.) |  | (Copilot CLI /   | |
|                    |  WinHTTP + JSON     |  |  Claude Code CLI)| |
|                    +---------------------+  +------------------+ |
+------------------------------------------------------------------+
```

Reuse of existing code:
- Use `Insert`/`Delete`/`Replace`/`MacroCommand` of `editwing::doc::Document` (`ewDoc.h`) as they
  are, as the unit for applying edits. Undo/Redo then works automatically with the existing mechanism.
- Add a new facade, `EditorAgent`, that is safe with regard to the UI thread, on top of
  `EwEdit::getDoc()`/`getView()`/`getCursor()` (`ewCtrl1.h`).
- Switching between several provider implementations follows the existing pattern where
  `NSearch`/`RSearch`/`PcreSearch` implement the `Searchable` interface of `Search.h`.

## 3. Component Details

### 3.1 EditorAgent (facade for editing operations)

Role: safely convert the edit requests from ChatController into a sequence of `editwing` Commands on
the UI thread, and apply them.

Expected interface (a design sketch, to be detailed at implementation time):
- `GetFullText(unicode string, no encoding specified)`
- `GetSelection(start, end)` … returned in a coordinate system for external use, such as line/column
  or character offset
- `ReplaceRange(start, end, newText)` … issues `editwing::doc::Replace` internally
- `InsertAt(pos, text)` … issues `editwing::doc::Insert`
- `ApplyMacro(edits[])` … groups several edits into a `MacroCommand`, as a single Undo unit
- Subscribe to change notifications equivalent to `on_text_update`, and tell the chat side that the
  edit is complete

Notes:
- `DPos` is an internal representation of editwing, so a layer is needed to convert to and from the
  coordinate system used with the outside (AI responses): line number + column number, or character
  offset.
- When applying `Insert`/`Delete`/`Replace` in succession, shifted positions are not adjusted
  automatically (as stated in a comment in `ewDoc.h`), so `EditorAgent` calculates the positions.
- Calls must always be made on the UI thread. AI responses arrive through a background thread or
  asynchronous I/O, so marshal them to the UI thread with `PostMessage` or similar.

### 3.2 ChatPane (chat UI)

- Added as a dockable pane or a modeless dialog.
- Has an input box, the conversation history, a busy indicator, a provider selection UI, and
  apply / revert buttons.
- Display strings are localized through `LangManager`, following the existing language file (`lang/`)
  mechanism.

### 3.3 ChatController

- Receives the input from ChatPane, builds the prompt and passes it to `IAiProvider`.
- Receives the AI response and interprets it as one of the following:
  - Normal conversation text (only shown in the chat history)
  - Edit instructions (a structured format, such as a JSON diff or `<edit>` tags) → requests
    `EditorAgent` to apply them
- Whether to apply edit instructions immediately, or after a preview and approval by the user, needs
  further study (to prevent accidents, a reasonable plan is to make "suggest → approve → apply" the
  default and allow automatic application with a setting).

### 3.4 IAiProvider (abstract AI provider interface)

Minimum contract (sketch):
```
class IAiProvider {
public:
    virtual bool SendChat(const ChatRequest& req, ChatResponseHandler& out) = 0;
    virtual void Cancel() = 0;
    virtual ~IAiProvider() {}
};
```

- `ChatRequest`: message history, model name and parameters (temperature and others, which a provider
  may ignore)
- `ChatResponseHandler`: a handler that receives streaming tokens / chunks through callbacks
  (the caller is responsible for passing them to the UI thread)

The implementations fall into two main families.

#### (A) HttpAiProvider family (generic APIs such as OpenAI / Azure OpenAI)
- Communication: the WinHTTP API (`winhttp.dll`, part of the OS, no additional DLL. Compatible with
  the policy of not using STL, exceptions or RTTI).
- JSON: either add a lightweight C library, comparable to a single header, to the workspace as an
  external library like `pcre2`/`libchardet`, or write a simple parser if the required fields are
  limited.
- Streaming: process SSE (Server-Sent Events) with asynchronous / chunked reception in WinHTTP.
- Settings: save the endpoint URL, API key and model name per profile in `ConfigManager`.
- Many OpenAI-compatible services (Ollama, LM Studio, OpenRouter and others) share a common schema,
  so a single "OpenAI-compatible adapter" can cover a considerable range. The Anthropic API and the
  Gemini API have different schemas and need individual adapters.

#### (B) ProcessAiProvider family (GitHub Copilot CLI / Claude Code CLI)
- Neither GitHub Copilot nor Claude Code officially provides a "generic chat completion HTTP API for
  third-party applications" (the Copilot REST API is for management and usage information, and Copilot
  Extensions work entirely within the GitHub Chat UI).
- The realistic way to integrate them is to **start the locally installed and authenticated CLI as an
  external process** and exchange standard input and output through pipes.
  - Claude Code: a headless mode such as `claude -p "prompt" --output-format stream-json` is officially
    provided, and supports structured and streaming output.
  - GitHub Copilot CLI: similarly expected to take a prompt on the CLI and return standard output
    (the detailed specification of non-interactive calls must be checked at introduction time).
- Implementation: connect the standard input and output of the child process with `CreateProcess` and
  anonymous pipes, and read asynchronously to update the streaming display. This adapter is also
  responsible for checking that the process is alive and for cancelling (terminating the process when
  `Cancel()` is called).
- Prerequisite: the user has already installed and logged in to each CLI (with a subscription).
  GreenPad is not expected to perform authentication flows such as OAuth on behalf of the user.

### 3.5 Settings

- Add a section for AI provider settings to `ConfigManager`.
  - List of providers (type: Http/Process, display name, endpoint or command path, API key, model name
    and so on)
  - Default provider
  - Whether to allow automatic application (the "suggest → approve → apply" setting above)
- Whether API keys may be saved as plain text needs further study (there are alternatives such as
  encrypted storage with Windows DPAPI).

## 4. Data Flow (example: "Refactor this function")

1. The user enters an instruction in ChatPane and sends it.
2. ChatController gets the selection or the text around the cursor through `EditorAgent` and includes
   it in the prompt.
3. The request is sent to the `IAiProvider` implementation chosen in the settings (for example,
   ProcessAiProvider = Claude Code).
4. The streaming response is shown in the conversation area of ChatPane in real time.
5. If the response contains edit instructions (in the structured format), ChatController extracts the
   diff.
6. Preview → approval by the user → applied all at once as a `MacroCommand` with
   `EditorAgent.ApplyMacro()`.
7. The result is recorded as one operation in the existing Undo/Redo chain.

## 5. Open Issues

- The response format for edit instructions (how to make the AI produce structured output; prompts must
  be adjusted for each provider).
- Whether automatic application or approval is the default, and the UI design for undoing.
- The privacy / security policy for sending file contents to external AI services (warnings for users
  who handle confidential files, options to limit what is sent, and so on).
- Checking the details of non-interactive calls of the GitHub Copilot CLI (flags, output format, how to
  detect the authentication state).
- How to store secrets such as API keys (plain text or DPAPI encryption).
- Whether to extend this to GreenStar (support in `GsMain`, conflicts with WordStar key operations).
- Consistency with the policy on binary size and dependencies (acceptable size increase when adding
  JSON/HTTP libraries).

## 6. Next Steps (to agree on before starting the implementation)

1. Decide the specification of the response format for edit instructions.
2. Decide whether approval or automatic application is the default.
3. Review and finalize the minimum contract (method signatures) of `IAiProvider`.
4. Decide on JSON processing (own implementation or an external library).
5. Once the above is settled, write a separate step-by-step implementation plan (for example in the
   order EditorAgent → HttpAiProvider → ProcessAiProvider → ChatPane/ChatController).
