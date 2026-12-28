// KeyMap.h
// Key assignments: the built-in standard table plus an optional definition
// file (key\<name>.key), including two-stroke keys such as "Ctrl+K S".
// See docs/keymap-spec.md
#pragma once
#include <windows.h>

class KeyMap
{
public:
	enum { KM_CTRL=1, KM_SHIFT=2, KM_ALT=4 };
	enum { KEYTEXT_MAX = 64 }; // Enough for any text made by GetKeyText()

	KeyMap();
	~KeyMap();

	// Start again from the standard assignments.
	void SetDefault();

	// Apply a definition file on top of the current assignments.
	// Returns false if the file can not be read (nothing is changed then).
	bool LoadFile( const wchar_t* path );
	// The same for text in memory. buf is modified, buf[len] must be writable.
	void LoadText( wchar_t* buf, size_t len );

	// Lines ignored by LoadFile()/LoadText(), and a "12: text" list of the
	// first few of them.
	int errors() const { return errors_; }
	const wchar_t* errorText() const { return errText_; }

	// Find the assignment of a key. vk2 is the second stroke, 0 for none.
	// *cmd is 0 when the key was explicitly assigned to None.
	bool Find( int mod, int vk, int vk2, UINT* cmd ) const;
	// Is it the first stroke of a two-stroke key?
	bool IsPrefix( int mod, int vk ) const;

	// Text of the key to show for a command, "" if it has none.
	bool GetKeyText( UINT cmd, wchar_t out[KEYTEXT_MAX] ) const;
	// Text to show while waiting for the second stroke: "^K", "F5"...
	static void GetPrefixText( int mod, int vk, wchar_t out[KEYTEXT_MAX] );

	// Replace the key part (after the tab) of all the menu items.
	void ApplyToMenu( HMENU menu ) const;

	// Is a file name safe to use? Only [A-Za-z0-9_-].
	static bool IsValidName( const wchar_t* name );

private:
	struct Bind
	{
		BYTE mod, vk, vk2, user; // user: comes from the file
		WORD cmd;                // 0: None
		int  line;
	};

	Bind* binds_;
	int   num_, cap_;
	int   errors_;
	wchar_t errText_[600];

	void Add( const Bind& b );
	void Remove( int i );
	int  IndexOf( int mod, int vk, int vk2 ) const;
	void AddError( int line, const wchar_t* text );
	static bool ParseKey( wchar_t* str, Bind* b );
	static bool ParseCommand( const wchar_t* str, WORD* cmd );
	static wchar_t* PutStroke( wchar_t* out, int mod, int vk );

	KeyMap( const KeyMap& );
	KeyMap& operator=( const KeyMap& );
};
