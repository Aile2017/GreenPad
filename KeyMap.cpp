#include "kilib/stdafx.h"
#include "kilib/kilib.h"
#include "rsrc/resource.h"
#include "KeyMap.h"
using namespace ki;

//-------------------------------------------------------------------------
// Names
//-------------------------------------------------------------------------

namespace {

struct CommandName { const wchar_t* name; WORD cmd; };

const CommandName kCommands[] = {
	// File
	{L"NewFile",           ID_CMD_NEWFILE},
	{L"OpenFile",          ID_CMD_OPENFILE},
	{L"ReopenFile",        ID_CMD_REOPENFILE},
	{L"OpenElevated",      ID_CMD_OPENELEVATED},
	{L"RefreshFile",       ID_CMD_REFRESHFILE},
	{L"SaveFile",          ID_CMD_SAVEFILE},
	{L"SaveFileAs",        ID_CMD_SAVEFILEAS},
	{L"Print",             ID_CMD_PRINT},
	{L"PageSetup",         ID_CMD_PAGESETUP},
	{L"SaveAndExit",       ID_CMD_SAVEEXIT},
	{L"DiscardAndExit",    ID_CMD_DISCARDEXIT},
	{L"Exit",              ID_CMD_EXIT},
	{L"QuickExit",         ID_CMD_QUICKEXIT},
	// Edit
	{L"Undo",              ID_CMD_UNDO},
	{L"Redo",              ID_CMD_REDO},
	{L"Cut",               ID_CMD_CUT},
	{L"Copy",              ID_CMD_COPY},
	{L"Paste",             ID_CMD_PASTE},
	{L"SelectAll",         ID_CMD_SELECTALL},
	{L"DateTime",          ID_CMD_DATETIME},
	{L"InsertUnicode",     ID_CMD_INSERTUNI},
	{L"ExternalFilter",    ID_CMD_EXFILTER},
	{L"DeleteToLineEnd",   ID_CMD_DELENDLINE},
	{L"DeleteToLineStart", ID_CMD_DELSTALINE},
	{L"DeleteToFileEnd",   ID_CMD_DELENDFILE},
	{L"DeleteToFileStart", ID_CMD_DELSTAFILE},
	{L"DeleteChar",        ID_CMD_DELCHAR},
	{L"DeleteCharBack",    ID_CMD_DELCHARBACK},
	{L"DeleteWord",        ID_CMD_DELWORD},
	{L"DeleteWordBack",    ID_CMD_DELWORDBACK},
	{L"DeleteLine",        ID_CMD_DELLINE},
	{L"ToggleInsert",      ID_CMD_INSMODE},
	{L"Indent",            ID_CMD_INDENT},
	{L"Unindent",          ID_CMD_UNINDENT},
	// Search
	{L"Find",              ID_CMD_FIND},
	{L"FindNext",          ID_CMD_FINDNEXT},
	{L"FindPrev",          ID_CMD_FINDPREV},
	{L"JumpToLine",        ID_CMD_JUMP},
	{L"TagJump",           ID_CMD_OPENSELECTION},
	{L"SelectionLength",   ID_CMD_SELECTIONLEN},
	// View
	{L"NoWrap",            ID_CMD_NOWRAP},
	{L"WrapWidth",         ID_CMD_WRAPWIDTH},
	{L"WrapWindow",        ID_CMD_WRAPWINDOW},
	{L"ZoomReset",         ID_CMD_ZOOMRZ},
	{L"ZoomIn",            ID_CMD_ZOOMUP},
	{L"ZoomOut",           ID_CMD_ZOOMDN},
	{L"ZoomDialog",        ID_CMD_ZOOMDLG},
	{L"ChooseFont",        ID_CMD_CHOOSEFONT},
	{L"StatusBar",         ID_CMD_STATUSBAR},
	{L"LineNumber",        ID_CMD_SHOWLINENO},
	{L"Underline",         ID_CMD_UNDERLINE},
	{L"ReadOnly",          ID_CMD_READONLY},
	{L"ScrollUp",          ID_CMD_SCROLLUP},
	{L"ScrollDown",        ID_CMD_SCROLLDOWN},
	// Others
	{L"Config",            ID_CMD_CONFIG},
	{L"ExternalCommand",   ID_CMD_EXTCMD},
	{L"Help",              ID_CMD_HELP},
	{L"NextWindow",        ID_CMD_NEXTWINDOW},
	{L"PrevWindow",        ID_CMD_PREVWINDOW},
	// Cursor
	{L"CursorUp",            ID_CMD_CURUP},
	{L"CursorDown",          ID_CMD_CURDOWN},
	{L"CursorLeft",          ID_CMD_CURLEFT},
	{L"CursorRight",         ID_CMD_CURRIGHT},
	{L"CursorUp3",           ID_CMD_CURUP3},
	{L"CursorDown3",         ID_CMD_CURDOWN3},
	{L"WordLeft",            ID_CMD_WORDLEFT},
	{L"WordRight",           ID_CMD_WORDRIGHT},
	{L"LineStart",           ID_CMD_LINESTART},
	{L"LineEnd",             ID_CMD_LINEEND},
	{L"FileStart",           ID_CMD_FILESTART},
	{L"FileEnd",             ID_CMD_FILEEND},
	{L"PageUp",              ID_CMD_PAGEUP},
	{L"PageDown",            ID_CMD_PAGEDOWN},
	{L"MatchingBrace",       ID_CMD_MATCHBRACE},
	{L"ScreenTop",           ID_CMD_SCREENTOP},
	{L"ScreenBottom",        ID_CMD_SCREENBOTTOM},
	{L"SelectUp",            ID_CMD_CURUP       +1},
	{L"SelectDown",          ID_CMD_CURDOWN     +1},
	{L"SelectLeft",          ID_CMD_CURLEFT     +1},
	{L"SelectRight",         ID_CMD_CURRIGHT    +1},
	{L"SelectUp3",           ID_CMD_CURUP3      +1},
	{L"SelectDown3",         ID_CMD_CURDOWN3    +1},
	{L"SelectWordLeft",      ID_CMD_WORDLEFT    +1},
	{L"SelectWordRight",     ID_CMD_WORDRIGHT   +1},
	{L"SelectLineStart",     ID_CMD_LINESTART   +1},
	{L"SelectLineEnd",       ID_CMD_LINEEND     +1},
	{L"SelectFileStart",     ID_CMD_FILESTART   +1},
	{L"SelectFileEnd",       ID_CMD_FILEEND     +1},
	{L"SelectPageUp",        ID_CMD_PAGEUP      +1},
	{L"SelectPageDown",      ID_CMD_PAGEDOWN    +1},
	{L"SelectMatchingBrace", ID_CMD_MATCHBRACE  +1},
	{L"SelectScreenTop",     ID_CMD_SCREENTOP   +1},
	{L"SelectScreenBottom",  ID_CMD_SCREENBOTTOM+1},
};

struct KeyName { const wchar_t* name; BYTE vk; };

// The first name of each key is the one displayed.
const KeyName kKeys[] = {
	{L"Enter",     VK_RETURN},
	{L"Esc",       VK_ESCAPE},
	{L"Tab",       VK_TAB},
	{L"Space",     VK_SPACE},
	{L"Backspace", VK_BACK},
	{L"Del",       VK_DELETE}, {L"Delete", VK_DELETE},
	{L"Ins",       VK_INSERT}, {L"Insert", VK_INSERT},
	{L"Home",      VK_HOME},
	{L"End",       VK_END},
	{L"PageUp",    VK_PRIOR},
	{L"PageDown",  VK_NEXT},
	{L"Up",        VK_UP},
	{L"Down",      VK_DOWN},
	{L"Left",      VK_LEFT},
	{L"Right",     VK_RIGHT},
};

//-------------------------------------------------------------------------
// Standard assignments. release/key/default.key must have the same contents.
// When a command has several keys, the menu shows the first one.
//-------------------------------------------------------------------------

enum { C=KeyMap::KM_CTRL, S=KeyMap::KM_SHIFT, A=KeyMap::KM_ALT };

struct DefBind { BYTE mod, vk; WORD cmd; };

const DefBind kDefault[] = {
	{C,   'N',       ID_CMD_NEWFILE},
	{C,   'O',       ID_CMD_OPENFILE},
	{C,   'R',       ID_CMD_REOPENFILE},
	{A,   VK_RETURN, ID_CMD_REOPENFILE},
	{C,   'L',       ID_CMD_OPENELEVATED},
	{C,   'S',       ID_CMD_SAVEFILE},
	{C|S, 'S',       ID_CMD_SAVEFILEAS},
	{0,   VK_F12,    ID_CMD_SAVEFILEAS},
	{C,   'P',       ID_CMD_PRINT},
	{C,   'E',       ID_CMD_SAVEEXIT},
	{C|S, 'E',       ID_CMD_DISCARDEXIT},
	{C,   'W',       ID_CMD_EXIT},
	{C,   VK_F4,     ID_CMD_EXIT},
	{0,   VK_ESCAPE, ID_CMD_QUICKEXIT},

	{C,   'Z',       ID_CMD_UNDO},
	{C,   'Y',       ID_CMD_REDO},
	{C,   'X',       ID_CMD_CUT},
	{S,   VK_DELETE, ID_CMD_CUT},
	{C,   'C',       ID_CMD_COPY},
	{C,   VK_INSERT, ID_CMD_COPY},
	{C,   'V',       ID_CMD_PASTE},
	{S,   VK_INSERT, ID_CMD_PASTE},
	{C,   'A',       ID_CMD_SELECTALL},
	{0,   VK_F6,     ID_CMD_DATETIME},
	{C,   'I',       ID_CMD_INSERTUNI},
	{C,   'G',       ID_CMD_EXFILTER},
	{C,   'K',       ID_CMD_DELENDLINE},
	{C,   'U',       ID_CMD_DELSTALINE},
	{C|S, 'K',       ID_CMD_DELENDFILE},
	{C|S, 'U',       ID_CMD_DELSTAFILE},
	{0,   VK_DELETE, ID_CMD_DELCHAR},
	{C,   VK_DELETE, ID_CMD_DELWORD},
	{C|S, VK_DELETE, ID_CMD_DELWORD},
	{0,   VK_BACK,   ID_CMD_DELCHARBACK},
	{S,   VK_BACK,   ID_CMD_DELCHARBACK},
	{C,   VK_BACK,   ID_CMD_DELWORDBACK},
	{C|S, VK_BACK,   ID_CMD_DELWORDBACK},
	{0,   VK_INSERT, ID_CMD_INSMODE},
	{C|S, VK_INSERT, ID_CMD_INSMODE},
	{0,   VK_TAB,    ID_CMD_INDENT},
	{S,   VK_TAB,    ID_CMD_UNINDENT},

	{C,   'F',       ID_CMD_FIND},
	{C,   'H',       ID_CMD_FIND},
	{0,   VK_F3,     ID_CMD_FINDNEXT},
	{S,   VK_F3,     ID_CMD_FINDPREV},
	{0,   VK_F2,     ID_CMD_FINDPREV},
	{C,   'J',       ID_CMD_JUMP},
	{0,   VK_F7,     ID_CMD_OPENSELECTION},
	{0,   VK_F8,     ID_CMD_SELECTIONLEN},

	{C,   '1',       ID_CMD_NOWRAP},
	{C,   '2',       ID_CMD_WRAPWIDTH},
	{C,   '3',       ID_CMD_WRAPWINDOW},
	{C,   '0',       ID_CMD_ZOOMRZ},
	{C,   VK_UP,     ID_CMD_ZOOMUP},
	{C,   VK_DOWN,   ID_CMD_ZOOMDN},
	{0,   VK_F1,     ID_CMD_HELP},
	{C,   VK_TAB,    ID_CMD_NEXTWINDOW},
	{C|S, VK_TAB,    ID_CMD_PREVWINDOW},

	{0,   VK_UP,     ID_CMD_CURUP},
	{S,   VK_UP,     ID_CMD_CURUP       +1},
	{C|S, VK_UP,     ID_CMD_CURUP3      +1},
	{0,   VK_DOWN,   ID_CMD_CURDOWN},
	{S,   VK_DOWN,   ID_CMD_CURDOWN     +1},
	{C|S, VK_DOWN,   ID_CMD_CURDOWN3    +1},
	{0,   VK_LEFT,   ID_CMD_CURLEFT},
	{S,   VK_LEFT,   ID_CMD_CURLEFT     +1},
	{C,   VK_LEFT,   ID_CMD_WORDLEFT},
	{C|S, VK_LEFT,   ID_CMD_WORDLEFT    +1},
	{0,   VK_RIGHT,  ID_CMD_CURRIGHT},
	{S,   VK_RIGHT,  ID_CMD_CURRIGHT    +1},
	{C,   VK_RIGHT,  ID_CMD_WORDRIGHT},
	{C|S, VK_RIGHT,  ID_CMD_WORDRIGHT   +1},
	{0,   VK_HOME,   ID_CMD_LINESTART},
	{S,   VK_HOME,   ID_CMD_LINESTART   +1},
	{C,   VK_HOME,   ID_CMD_FILESTART},
	{C|S, VK_HOME,   ID_CMD_FILESTART   +1},
	{0,   VK_END,    ID_CMD_LINEEND},
	{S,   VK_END,    ID_CMD_LINEEND     +1},
	{C,   VK_END,    ID_CMD_FILEEND},
	{C|S, VK_END,    ID_CMD_FILEEND     +1},
	{0,   VK_PRIOR,  ID_CMD_PAGEUP},
	{S,   VK_PRIOR,  ID_CMD_PAGEUP      +1},
	{C,   VK_PRIOR,  ID_CMD_PAGEUP},
	{C|S, VK_PRIOR,  ID_CMD_PAGEUP      +1},
	{0,   VK_NEXT,   ID_CMD_PAGEDOWN},
	{S,   VK_NEXT,   ID_CMD_PAGEDOWN    +1},
	{C,   VK_NEXT,   ID_CMD_PAGEDOWN},
	{C|S, VK_NEXT,   ID_CMD_PAGEDOWN    +1},
	{C,   'B',       ID_CMD_MATCHBRACE},
	{C|S, 'B',       ID_CMD_MATCHBRACE  +1},
};

inline bool isBlank( wchar_t c ) { return c==L' ' || c==L'\t' || c==L'\r'; }

// Remove the blanks on both ends (in place)
wchar_t* Trim( wchar_t* s )
{
	while( isBlank(*s) ) ++s;
	wchar_t* e = s + my_lstrlenW(s);
	while( e>s && isBlank(e[-1]) ) --e;
	*e = L'\0';
	return s;
}

inline bool isFuncKey( int vk ) { return VK_F1<=vk && vk<=VK_F24; }
inline bool isCharKey( int vk )
	{ return (L'A'<=vk && vk<=L'Z') || (L'0'<=vk && vk<=L'9') || vk==VK_SPACE; }

// "K", "F12", "PageUp"... 0 if unknown.
BYTE KeyFromName( const wchar_t* s )
{
	const wchar_t c = s[0];
	if( c && !s[1] )
	{
		if( L'a'<=c && c<=L'z' ) return (BYTE)(c - L'a' + 'A');
		if( (L'A'<=c && c<=L'Z') || (L'0'<=c && c<=L'9') ) return (BYTE)c;
		return 0;
	}
	if( (c==L'F' || c==L'f') && L'1'<=s[1] && s[1]<=L'9' )
	{
		int n = s[1]-L'0';
		if( s[2] )
		{
			if( s[2]<L'0' || L'9'<s[2] || s[3] ) return 0;
			n = n*10 + s[2]-L'0';
		}
		return n<=24 ? (BYTE)(VK_F1 + n-1) : 0;
	}
	for( size_t i=0; i<countof(kKeys); ++i )
		if( my_lstrcmpiAsciiW( s, kKeys[i].name ) == 0 )
			return kKeys[i].vk;
	return 0;
}

// One stroke: "Ctrl+Shift+K" (in place)
bool ParseStroke( wchar_t* s, BYTE* mod, BYTE* vk )
{
	*mod = 0;
	for(;;)
	{
		wchar_t* p = s;
		while( *p && *p!=L'+' ) ++p;
		if( !*p )
			return 0 != (*vk = KeyFromName( s ));
		*p = L'\0';
		if(      my_lstrcmpiAsciiW( s, L"Ctrl"  )==0 ) *mod |= C;
		else if( my_lstrcmpiAsciiW( s, L"Shift" )==0 ) *mod |= S;
		else if( my_lstrcmpiAsciiW( s, L"Alt"   )==0 ) *mod |= A;
		else return false;
		s = p+1;
	}
}

inline wchar_t* Put( wchar_t* out, const wchar_t* s )
{
	while( *s ) *out++ = *s++;
	*out = L'\0';
	return out;
}

} // namespace

//-------------------------------------------------------------------------
// Table
//-------------------------------------------------------------------------

KeyMap::KeyMap()
	: binds_ (NULL), num_(0), cap_(0), errors_(0)
{
	errText_[0] = L'\0';
	SetDefault();
}

KeyMap::~KeyMap()
{
	delete [] binds_;
}

void KeyMap::SetDefault()
{
	num_ = 0;
	for( size_t i=0; i<countof(kDefault); ++i )
	{
		Bind b = { kDefault[i].mod, kDefault[i].vk, 0, 0, kDefault[i].cmd, 0 };
		Add( b );
	}
}

void KeyMap::Add( const Bind& b )
{
	if( num_ == cap_ )
	{
		int cap = cap_ ? cap_*2 : 128;
		Bind* p = new Bind[cap];
		for( int i=0; i<num_; ++i )
			p[i] = binds_[i];
		delete [] binds_;
		binds_ = p;
		cap_ = cap;
	}
	binds_[num_++] = b;
}

void KeyMap::Remove( int i )
{
	for( --num_; i<num_; ++i ) // Keep the order
		binds_[i] = binds_[i+1];
}

int KeyMap::IndexOf( int mod, int vk, int vk2 ) const
{
	for( int i=0; i<num_; ++i )
		if( binds_[i].vk==vk && binds_[i].mod==mod && binds_[i].vk2==vk2 )
			return i;
	return -1;
}

bool KeyMap::Find( int mod, int vk, int vk2, UINT* cmd ) const
{
	int i = IndexOf( mod, vk, vk2 );
	if( i < 0 )
		return false;
	*cmd = binds_[i].cmd;
	return true;
}

bool KeyMap::IsPrefix( int mod, int vk ) const
{
	for( int i=0; i<num_; ++i )
		if( binds_[i].vk2 && binds_[i].cmd && binds_[i].vk==vk && binds_[i].mod==mod )
			return true;
	return false;
}

//-------------------------------------------------------------------------
// Definition file
//-------------------------------------------------------------------------

bool KeyMap::IsValidName( const wchar_t* name )
{
	int n = 0;
	for( ; name[n]; ++n )
	{
		const wchar_t c = name[n];
		if( !( (L'A'<=c && c<=L'Z') || (L'a'<=c && c<=L'z')
		    || (L'0'<=c && c<=L'9') || c==L'-' || c==L'_' ) )
			return false;
	}
	return 0<n && n<=64;
}

bool KeyMap::LoadFile( const wchar_t* path )
{
	enum { MAX_SIZE = 256*1024 }; // Way more than any reasonable definition

	HANDLE h = ::CreateFileW( path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return false;

	bool ok = false;
	DWORD hi=0, size = ::GetFileSize( h, &hi ), read=0;
	if( hi==0 && size<=MAX_SIZE )
	{
		char*    raw = new char[size+1];
		wchar_t* buf = new wchar_t[size+1]; // UTF-16 is never longer than UTF-8
		if( ::ReadFile( h, raw, size, &read, NULL ) )
		{
			int len = read ? ::MultiByteToWideChar( CP_UTF8, 0, raw, (int)read, buf, (int)size ) : 0;
			ok = ( len>0 || read==0 );
			if( ok )
				LoadText( buf, len );
		}
		delete [] buf;
		delete [] raw;
	}
	::CloseHandle( h );
	return ok;
}

bool KeyMap::ParseCommand( const wchar_t* str, WORD* cmd )
{
	if( my_lstrcmpiAsciiW( str, L"None" ) == 0 )
	{
		*cmd = 0;
		return true;
	}
	for( size_t i=0; i<countof(kCommands); ++i )
		if( my_lstrcmpiAsciiW( str, kCommands[i].name ) == 0 )
		{
			*cmd = kCommands[i].cmd;
			return true;
		}
	return false;
}

bool KeyMap::ParseKey( wchar_t* s, Bind* b )
{
	// Split "Ctrl+K S" at the blanks
	wchar_t* s2 = s;
	while( *s2 && !isBlank(*s2) ) ++s2;
	if( *s2 )
	{
		*s2++ = L'\0';
		while( isBlank(*s2) ) ++s2;
	}

	if( !ParseStroke( s, &b->mod, &b->vk ) )
		return false;

	b->vk2 = 0;
	if( *s2 )
	{
		BYTE mod2;
		// Esc always cancels, and Ctrl/Shift make no difference.
		// A third stroke makes ParseStroke() fail because of the blank.
		return ( (b->mod & (C|A)) || isFuncKey(b->vk) )
		    && ParseStroke( s2, &mod2, &b->vk2 )
		    && !(mod2 & A) && b->vk2!=VK_ESCAPE;
	}
	// Do not take the keys used to type text
	return (b->mod & (C|A)) || !isCharKey(b->vk);
}

void KeyMap::AddError( int line, const wchar_t* text )
{
	enum { MAX_LINES=8, MAX_TEXT=50 }; // Always fits in errText_
	if( ++errors_ > MAX_LINES )
	{
		if( errors_ == MAX_LINES+1 )
			Put( errText_ + my_lstrlenW(errText_), L"\n..." );
		return;
	}
	wchar_t num[16];
	::wsprintfW( num, L"\n%d: ", line );
	wchar_t* p = Put( errText_ + my_lstrlenW(errText_), num );
	for( int i=0; text[i]; ++i )
	{
		if( i == MAX_TEXT )
		{
			p = Put( p, L"..." );
			break;
		}
		*p++ = text[i]<L' ' ? L' ' : text[i];
	}
	*p = L'\0';
}

void KeyMap::LoadText( wchar_t* p, size_t len )
{
	wchar_t* const end = p + len;
	*end = L'\0';
	if( p<end && *p==0xFEFF )
		++p;

	for( int line=1; p<end; ++line )
	{
		wchar_t* s = p;
		while( p<end && *p!=L'\n' ) ++p;
		*p++ = L'\0'; // p is at most end, which is writable

		for( wchar_t* c=s; *c; ++c )
			if( *c==L';' || *c==L'#' )
				{ *c = L'\0'; break; }
		s = Trim( s );
		if( !*s )
			continue;

		wchar_t org[56]; // The parser breaks the text, keep the start for the message
		::lstrcpynW( org, s, countof(org) );

		wchar_t* eq = s;
		while( *eq && *eq!=L'=' ) ++eq;
		Bind b = { 0, 0, 0, 1, 0, line };
		if( *eq )
		{
			*eq = L'\0';
			if( ParseKey( Trim(s), &b ) && ParseCommand( Trim(eq+1), &b.cmd ) )
			{
				int i = IndexOf( b.mod, b.vk, b.vk2 );
				if( i >= 0 )
					Remove( i ); // The last one wins
				Add( b );
				continue;
			}
		}
		AddError( line, org );
	}

	// A key can not run a command and wait for a second stroke
	for( int i=0; i<num_; )
	{
		const Bind b = binds_[i];
		if( b.vk2 || !IsPrefix( b.mod, b.vk ) )
		{
			++i;
			continue;
		}
		if( b.user && b.cmd )
		{
			wchar_t key[KEYTEXT_MAX];
			PutStroke( key, b.mod, b.vk );
			AddError( b.line, key );
		}
		Remove( i );
	}
}

//-------------------------------------------------------------------------
// Texts
//-------------------------------------------------------------------------

wchar_t* KeyMap::PutStroke( wchar_t* out, int mod, int vk )
{
	if( mod & C ) out = Put( out, L"Ctrl+" );
	if( mod & A ) out = Put( out, L"Alt+" );
	if( mod & S ) out = Put( out, L"Shift+" );
	if( isFuncKey(vk) )
		return out + ::wsprintfW( out, L"F%d", vk-VK_F1+1 );
	for( size_t i=0; i<countof(kKeys); ++i )
		if( kKeys[i].vk == vk )
			return Put( out, kKeys[i].name );
	*out++ = (wchar_t)vk;
	*out = L'\0';
	return out;
}

void KeyMap::GetPrefixText( int mod, int vk, wchar_t out[KEYTEXT_MAX] )
{
	if( mod==C && isCharKey(vk) && vk!=VK_SPACE )
	{
		out[0] = L'^';
		out[1] = (wchar_t)vk;
		out[2] = L'\0';
	}
	else
		PutStroke( out, mod, vk );
}

bool KeyMap::GetKeyText( UINT cmd, wchar_t out[KEYTEXT_MAX] ) const
{
	out[0] = L'\0';
	// What the user wrote comes first
	for( int user=1; user>=0; --user )
		for( int i=0; i<num_; ++i )
			if( binds_[i].cmd==cmd && binds_[i].user==user )
			{
				wchar_t* p = PutStroke( out, binds_[i].mod, binds_[i].vk );
				if( binds_[i].vk2 )
				{
					*p++ = L' ';
					PutStroke( p, 0, binds_[i].vk2 );
				}
				return true;
			}
	return false;
}

void KeyMap::ApplyToMenu( HMENU menu ) const
{
	const int n = ::GetMenuItemCount( menu );
	for( int i=0; i<n; ++i )
	{
		if( HMENU sub = ::GetSubMenu( menu, i ) )
		{
			ApplyToMenu( sub );
			continue;
		}
		const UINT id = ::GetMenuItemID( menu, i );
		if( id==0 || id==(UINT)-1 )
			continue;

		wchar_t text[256];
		MENUITEMINFOW mi = { sizeof(mi) };
		mi.fMask = MIIM_STRING;
		mi.dwTypeData = text;
		mi.cch = countof(text) - KEYTEXT_MAX - 1;
		if( !::GetMenuItemInfoW( menu, i, TRUE, &mi ) )
			continue;

		wchar_t key[KEYTEXT_MAX];
		// "Delete" in the menu shows the key that deletes the selection
		GetKeyText( id==ID_CMD_DELETE ? ID_CMD_DELCHAR : id, key );

		wchar_t* tab = text;
		while( *tab && *tab!=L'\t' ) ++tab;

		// Keep the item if it already shows this key: some languages have
		// the mnemonic there ("Cut\tCtrl+&X").
		const wchar_t *a = *tab ? tab+1 : tab, *b = key;
		for( ;; ++a )
		{
			if( *a == L'&' ) continue;
			if( *a != *b || !*a ) break;
			++b;
		}
		if( *a == *b )
			continue;

		if( key[0] )
		{
			*tab++ = L'\t';
			Put( tab, key );
		}
		else
			*tab = L'\0';

		mi.dwTypeData = text;
		::SetMenuItemInfoW( menu, i, TRUE, &mi );
	}
}
