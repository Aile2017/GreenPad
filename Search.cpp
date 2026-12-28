
#include "kilib/stdafx.h"
#include "rsrc/resource.h"
#include "Search.h"
#include "NSearch.h"
#include "RSearch.h"
#include "PcreSearch.h"
#include "LangManager.h"

using namespace ki;
using namespace editwing;
using view::VPos;



//-------------------------------------------------------------------------

SearchManager::SearchManager( ki::Window& w, editwing::EwEdit& e )
	: DlgImpl( IDD_FINDREPLACE )
	, edit_( e )
	, searcher_( NULL )
	, bIgnoreCase_( true ) // 1.08 default true
	, bRegExp_( false )
	, bDownSearch_( true )
	, bChanged_ (false )
	, inichanged_( false )
	, readonly_( false )
	, selActive_( false )
{
}

SearchManager::~SearchManager()
{
	if(searcher_)
		delete searcher_;
}

void SearchManager::SaveToINI()
{
	if (inichanged_)
	{
		ki::IniFile ini;
		inichanged_ = false;
		ini.SetSectionAsUserName();
		ini.PutBool( TEXT("SearchIgnoreCase"), bIgnoreCase_ );
		ini.PutBool( TEXT("SearchRegExp"), bRegExp_ );
	}
}

void SearchManager::LoadFromINI()
{
	ki::IniFile ini;
	inichanged_ = false;
	ini.SetSectionAsUserName();
	bIgnoreCase_ = ini.GetBool( TEXT("SearchIgnoreCase"), bIgnoreCase_ );
	bRegExp_     = ini.GetBool( TEXT("SearchRegExp"), bRegExp_ );
}

//-------------------------------------------------------------------------
// Dialogue related
//-------------------------------------------------------------------------

void SearchManager::ShowDlg()
{
//	GoModal( ::GetParent(edit_.hwnd()) );
	if( isAlive() )
	{
		SetActive();
	}
	else
	{
		GoModeless( ::GetParent(edit_.hwnd()) );
		SetCenter(hwnd(), edit_.hwnd());
		ShowUp();
	}
}

bool SearchManager::TrapMsg(MSG* msg)
{
	if( ! isAlive() || type()==MODAL )
		return false;
	return DlgImpl::PreTranslateMessage(msg);
}

void SearchManager::on_init()
{
	if( bIgnoreCase_ ) CheckItem( IDC_IGNORECASE );
	if( bRegExp_ )     CheckItem( IDC_REGEXP );

	// If PCRE2 is enabled, add version to regular expression checkbox
	{
		wchar_t ver[64];
		if( PcreSearch::GetVersionStr( ver, countof(ver) ) )
		{
			wchar_t cap[160]; // newcap must also hold the version
			GetItemText( IDC_REGEXP, countof(cap), cap );
			wchar_t newcap[256];
			::wsprintfW( newcap, L"%s (PCRE2 %s)", cap, ver );
			SetItemText( IDC_REGEXP, newcap );
		}
	}

	// Disable replace controls in readonly mode
	if( readonly_ )
	{
		HWND replaceLabel = ::GetWindow( item(IDC_REPLACEBOX), GW_HWNDPREV );
		if( replaceLabel )
			::EnableWindow( replaceLabel, FALSE );
		::EnableWindow( item(IDC_REPLACEBOX), FALSE );
		::EnableWindow( item(ID_REPLACENEXT), FALSE );
		::EnableWindow( item(ID_REPLACEALL), FALSE );
	}

	const VPos *stt, *end;
	edit_.getCursor().getCurPos( &stt, &end );
	// Set non multiline selection as find string.
	if( edit_.getCursor().isSelected() && stt->tl == end->tl )
	{
		// When it's selected, it basically displays it in a box.
		ulong dmy;
		aarr<unicode> str = edit_.getCursor().getSelectedStr();

		ulong len=0;
		for( ; str[len]!=L'\0' && str[len]!=L'\n'; ++len );
		str[len] = L'\0';

		if( searcher_ &&
		    searcher_->Search( str.get(), len, 0, &dmy, &dmy ) )
		{
			SetItemText( IDC_FINDBOX, findStr_.c_str() );
		}
		else
		{
			SetItemText( IDC_FINDBOX, str.get() );
		}
	}
	else
	{
		SetItemText( IDC_FINDBOX, findStr_.c_str() );
	}

	SetItemText( IDC_REPLACEBOX, replStr_.c_str() );

	fillFromHistoric(IDC_FINDBOX,    findHistoric_, countof(findHistoric_) );
	fillFromHistoric(IDC_REPLACEBOX, replHistoric_, countof(replHistoric_) );

	::SetFocus( item(IDC_FINDBOX) );
	SendMsgToItem( IDC_FINDBOX, EM_SETSEL, 0, ::GetWindowTextLength(item(IDC_FINDBOX)) );
	
	bChanged_ = true;
}

void SearchManager::on_destroy()
{
	bChanged_ = false;
}

bool SearchManager::on_command( UINT cmd, UINT id, HWND ctrl )
{
	if( cmd==CBN_SELCHANGE || cmd == CBN_EDITCHANGE )
	{
		// Remember that there was a string change
		bChanged_ = true;
	}
	else if( cmd==BN_CLICKED )
	{
		switch( id )
		{
		// Remember checkbox changes
		case IDC_IGNORECASE:
		case IDC_REGEXP:
			bChanged_ = true;
			break;
		// if the button is pressed
		case ID_FINDNEXT:
			on_findnext();
			break;
		case ID_FINDPREV:
			on_findprev();
			break;
		case ID_REPLACENEXT:
			on_replacenext();
			break;
		case ID_REPLACEALL:
			on_replaceall();
			break;
		}
	}
	else
	{
		return false;
	}
	return true;
}

bool SearchManager::on_cancel()
{
	UpdateData();

	saveToHistoric(IDC_FINDBOX,    findHistoric_, countof(findHistoric_) );
	saveToHistoric(IDC_REPLACEBOX, replHistoric_, countof(replHistoric_) );

	return true;
}

void SearchManager::on_findnext()
{
	DetectSelectionRange();
	UpdateData();
	ConstructSearcher();
	if( isReady() )
	{
		FindNextImpl();
//		End( IDOK );
	}
}

void SearchManager::on_findprev()
{
	DetectSelectionRange();
	UpdateData();
	ConstructSearcher( false );
	if( isReady() )
		FindPrevImpl();
}

void SearchManager::on_replacenext()
{
	UpdateData();
	ConstructSearcher();
	if( isReady() )
		ReplaceImpl();
}

void SearchManager::on_replaceall()
{
	UpdateData();
	ConstructSearcher();
	if( isReady() )
		ReplaceAllImpl();
}

void SearchManager::UpdateData()
{
	// Import changes from dialog
	bool IgnoreCase = isItemChecked( IDC_IGNORECASE );
	bool RegExp     = isItemChecked( IDC_REGEXP );

	// Must we save save to ini?
	inichanged_ = bIgnoreCase_ != IgnoreCase || RegExp != bRegExp_;
	bIgnoreCase_ = IgnoreCase;
	bRegExp_ = RegExp;

	SaveToINI();

	TCHAR* str;
	LRESULT n = SendMsgToItem( IDC_FINDBOX, WM_GETTEXTLENGTH );
	str = (TCHAR*)TS.alloc( sizeof(TCHAR) * (n+1) );
	if( str )
	{
		GetItemText( IDC_FINDBOX, n+1, str );
		findStr_ = str;
		AddToComboBoxHistoric(IDC_FINDBOX, str);
		TS.freelast( str, sizeof(TCHAR) * (n+1) );
	}

	n = SendMsgToItem( IDC_REPLACEBOX, WM_GETTEXTLENGTH );
	str = (TCHAR*)TS.alloc( sizeof(TCHAR) * (n+1) );
	if( str )
	{
		GetItemText( IDC_REPLACEBOX, n+1, str );
		replStr_ = str;
		AddToComboBoxHistoric(IDC_REPLACEBOX, str);
		TS.freelast( str, sizeof(TCHAR) * (n+1) );
	}
}

void SearchManager::ConstructSearcher( bool down )
{
	bChanged_ = (bChanged_ || (bDownSearch_ != down));
	if( (bChanged_ || !isReady()) && findStr_.len()!=0 )
	{
		// Created by searcher
		bDownSearch_ = down;
		const unicode *u = findStr_.ConvToWChar();

		if( searcher_ )
			delete searcher_;
		searcher_ = NULL;
		if( bRegExp_ )
		{
			if( PcreSearch::IsAvailable() )
				searcher_ = new PcreSearch( u, !bIgnoreCase_, bDownSearch_ );
			else
			searcher_ = new RSearch( u, !bIgnoreCase_, bDownSearch_ );
		}
		else
			if( bDownSearch_ )
				if( bIgnoreCase_ )
					searcher_ = new NSearch<IgnoreCase>(u);
				else
					searcher_ = new NSearch<CaseSensitive>(u);
			else
				if( bIgnoreCase_ )
					searcher_ = new NSearchRev<IgnoreCase>(u);
				else
					searcher_ = new NSearchRev<CaseSensitive>(u);

		findStr_.FreeWCMem(u);

		// End of change flag
		bChanged_ = false;
	}
}



//-------------------------------------------------------------------------

void SearchManager::FindNext()
{
	DetectSelectionRange();
	if( !isReady() )
	{
		ShowDlg();
	}
	else
	{
		ConstructSearcher();
		if( isReady() )
			FindNextImpl();
	}
}

void SearchManager::FindPrev()
{
	DetectSelectionRange();
	if( !isReady() )
	{
		ShowDlg();
	}
	else
	{
		ConstructSearcher( false );
		if( isReady() )
			FindPrevImpl();
	}
}



//-------------------------------------------------------------------------
// Implementation of actual processing
//-------------------------------------------------------------------------

void SearchManager::DetectSelectionRange()
{
	const VPos *stt, *end;
	edit_.getCursor().getCurPos( &stt, &end );

	if( selActive_ )
	{
		// Keep the saved range if the cursor is still within it
		// (i.e. it was moved there by a previous Find Next/Prev hit).
		DPos curStt( stt->tl, stt->ad );
		DPos curEnd( end->tl, end->ad );
		if( selStart_ <= curStt && curEnd <= selEnd_ )
			return;
		selActive_ = false;
	}

	// Fresh detection: only multi-line selections define a search range.
	// Single-line selections are treated as the current cursor position.
	selActive_ = (stt->tl != end->tl);
	if( selActive_ )
	{
		if( *stt < *end ) { selStart_ = *stt; selEnd_ = *end; }
		else              { selStart_ = *end; selEnd_ = *stt; }
	}
}

void SearchManager::FindNextImpl(bool redo)
{

	// Get current cursor position
	const VPos *stt, *end;
	edit_.getCursor().getCurPos( &stt, &end );

	// Search start: just past the start of current selection
	DPos s = *stt;
	if( *stt != *end )
	{
		if( stt->ad == edit_.getDoc().len(stt->tl) )
			s = DPos( stt->tl+1, 0 );
		else
			s = DPos( stt->tl, stt->ad+1 );
	}

	// Search (stop at selection end when in range mode)
	DPos b, e;
	bool found = FindNextFromImpl( s, &b, &e ) && (!selActive_ || e <= selEnd_);
	// If a zero-width match landed exactly on the search start (e.g. ^ when
	// cursor is already at column 0), advance by one and retry so Find Next
	// moves forward instead of re-selecting the same invisible match.
	if( found && b.tl == e.tl && b.ad == e.ad && b.tl == s.tl && b.ad == s.ad )
	{
		const doc::Document& d = edit_.getDoc();
		DPos s2 = (s.ad < d.len(s.tl))
			? DPos(s.tl, s.ad + 1)
			: DPos(s.tl + 1, 0);
		found = FindNextFromImpl( s2, &b, &e ) && (!selActive_ || e <= selEnd_);
	}
	if( found )
	{
		edit_.getCursor().MoveCur( b, false );
		edit_.getCursor().MoveCur( e, true );
		return;
	}

	// Not found — offer wrap-around
	if( !redo )
	{
		UINT msgId = selActive_ ? IDS_NOTFOUND_SELDOWN : IDS_NOTFOUNDDOWN;
		if( IDOK == MsgBox( RzsString(msgId).c_str(), NULL, MB_OKCANCEL ) )
		{
			DPos wrapStart = selActive_ ? selStart_ : DPos(0, 0);
			edit_.getCursor().MoveCur( wrapStart, false );
			FindNextImpl(true);
		}
	}
	else
	{
		MsgBox( RzsString(IDS_NOTFOUND).c_str(), NULL, MB_OK );
	}
}


void SearchManager::FindPrevImpl(bool redo)
{

	// Get current cursor position
	const VPos *stt, *end;
	edit_.getCursor().getCurPos( &stt, &end );

	if( stt->ad!=0 || stt->tl!=0 )
	{
		// Search start: one character before current selection start
		DPos s;
		if( stt->ad == 0 )
			s = DPos( stt->tl-1, edit_.getDoc().len(stt->tl-1) );
		else
			s = DPos( stt->tl, stt->ad-1 );

		// Search (stop at selection start when in range mode)
		DPos b, e;
		if( FindPrevFromImpl( s, &b, &e ) && (!selActive_ || selStart_ <= b) )
		{
			edit_.getCursor().MoveCur( b, false );
			edit_.getCursor().MoveCur( e, true );
			return;
		}
	}

	// Not found — offer wrap-around
	if( !redo )
	{
		UINT msgId = selActive_ ? IDS_NOTFOUND_SELUP : IDS_NOTFOUNDUP;
		if( IDOK == MsgBox( RzsString(msgId).c_str(), NULL, MB_OKCANCEL ) )
		{
			const doc::Document& d = edit_.getDoc();
			DPos wrapEnd = selActive_ ? selEnd_
			                          : DPos( d.tln()-1, d.len(d.tln()-1) );
			edit_.getCursor().MoveCur( wrapEnd, false );
			FindPrevImpl(true);
		}
	}
	else
	{
		MsgBox( RzsString(IDS_NOTFOUND).c_str(), NULL, MB_OK );
	}
}

bool SearchManager::FindNextFromImpl( DPos s, DPos* beg, DPos* end )
{
	// Search one line at a time
	const doc::Document& d = edit_.getDoc();
	for( ulong mbg,med,e=d.tln(); s.tl<e; ++s.tl, s.ad=0 )
		if( searcher_ && searcher_->Search(
			d.tl(s.tl), d.len(s.tl), s.ad, &mbg, &med ) )
		{
			beg->tl = end->tl = s.tl;
			beg->ad = mbg;
			end->ad = med;
			return true; // Discovery, Found!
		}
	return false;
}

bool SearchManager::FindPrevFromImpl( DPos s, DPos* beg, DPos* end )
{
	// Search one line at a time
	const doc::Document& d = edit_.getDoc();
	for( ulong mbg,med; ; s.ad=d.len(--s.tl) )
	{
		if( searcher_ && searcher_->Search(
			d.tl(s.tl), d.len(s.tl), s.ad, &mbg, &med ) )
		{
			beg->tl = end->tl = s.tl;
			beg->ad = mbg;
			end->ad = med;
			return true; // Discovery, Found!
		}
		if( s.tl==0 )
			break;
	}
	return false;
}

// Expand \0-\9 backreferences in replacement string.
// \0 = full match, \1-\9 = capture groups.
// \\ = literal backslash.
// If out is NULL, only computes and returns the expanded length.
static size_t DoExpandRepl(
	const unicode* repl, ulong replLen,
	const unicode* line,
	Searchable* searcher,
	unicode* out )
{
	size_t outLen = 0;
	for( ulong i = 0; i < replLen; i++ )
	{
		if( repl[i] == L'\\' && i + 1 < replLen )
		{
			unicode next = repl[i+1];
			if( next >= L'0' && next <= L'9' )
			{
				ulong n = (ulong)(next - L'0');
				ulong mbg, med;
				if( searcher->getCapture(n, &mbg, &med) )
				{
					ulong len = med - mbg;
					if( out ) ::memcpy( out + outLen, line + mbg, len * sizeof(unicode) );
					outLen += len;
				}
				else
				{
					if( out ) { out[outLen] = L'\\'; out[outLen+1] = next; }
					outLen += 2;
				}
				i++;
			}
			else if( next == L'\\' )
			{
				if( out ) out[outLen] = L'\\';
				outLen++;
				i++;
			}
			else
			{
				if( out ) out[outLen] = repl[i];
				outLen++;
			}
		}
		else
		{
			if( out ) out[outLen] = repl[i];
			outLen++;
		}
	}
	return outLen;
}

// Returns the expanded text, or NULL if it is too large.
// Release it with mem().DeAlloc( p, (*outLen+1)*sizeof(unicode) ).
static unicode* ExpandRepl(
	const unicode* repl, ulong replLen,
	const unicode* line, Searchable* searcher, ulong* outLen )
{
	const size_t len = DoExpandRepl( repl, replLen, line, searcher, NULL );
	unicode* out = NULL;
	if( len < 0x3fffffff )
		out = (unicode*)mem().Alloc( (len+1) * sizeof(unicode) );
	if( !out )
	{
		::MessageBox( ::GetActiveWindow(), TEXT("Not enough memory. Nothing was replaced."), NULL, MB_OK|MB_ICONERROR );
		return NULL;
	}
	DoExpandRepl( repl, replLen, line, searcher, out );
	out[len] = L'\0';
	*outLen = (ulong)len;
	return out;
}

void SearchManager::ReplaceImpl()
{
	// Get cursor position
	const VPos *stt, *end;
	edit_.getCursor().getCurPos( &stt, &end );

	// Search from the beginning of the selection range
	DPos b, e;
	if( FindNextFromImpl( *stt, &b, &e ) )
	{
		if( e == *end )
		{
			const wchar_t* replPat = replStr_.ConvToWChar();
			const ulong replPatLen = my_lstrlenW( replPat );

			const unicode* line = edit_.getDoc().tl(b.tl);
			ulong ulen;
			unicode* ustr;
			if( bRegExp_ )
			{
				ustr = ExpandRepl( replPat, replPatLen, line, searcher_, &ulen );
				if( !ustr )
				{
					replStr_.FreeWCMem( replPat );
					return;
				}
			}
			else
			{
				ulen = replPatLen;
				ustr = const_cast<unicode*>(replPat);
			}

			// replacement
			edit_.getDoc().Execute( doc::Replace(b, e, ustr, ulen) );

			if( bRegExp_ )
				mem().DeAlloc( ustr, (ulen+1) * sizeof(unicode) );
			replStr_.FreeWCMem( replPat );

			if( FindNextFromImpl( DPos(b.tl,b.ad+ulen), &b, &e ) )
			{
				// Select next
				edit_.getCursor().MoveCur( b, false );
				edit_.getCursor().MoveCur( e, true );
				return;
			}
		}
		else
		{
			// If not, just select it
			edit_.getCursor().MoveCur( b, false );
			edit_.getCursor().MoveCur( e, true );
			return;
		}
	}
	// If not found
	MsgBox( RzsString(IDS_NOTFOUND).c_str(), NULL, MB_OK );
}

void SearchManager::ReplaceAllImpl()
{
	// First, register all replacements to be executed here.
	doc::MacroCommand mcr;

	// Replaced string
	const wchar_t* replPat = replStr_.ConvToWChar();
	const ulong replPatLen = my_lstrlenW( replPat );

	// Get selection position
	const VPos *stt, *end;
	edit_.getCursor().getCurPos( &stt, &end );
	DPos oristt = *stt;

	// Set begining and end for replace all
	// if multi-line selection
	DPos s(0,0), dend(0, 0);
	bool noselection = true;
	if(stt->tl != end->tl)
	{ // Multi-line selection
		noselection = false;
		s = *stt; // Start of selection
		dend = *end; // End of selection
	}

	// Search from the beginning of the document (or selection)
	int dif=0;
	ulong lastExpandedLen = replPatLen;
	DPos b, e;
	while( FindNextFromImpl( s, &b, &e ) && (noselection || e <= dend) )
	{ // search until the end of selection if any
		if( s.tl != b.tl ) dif = 0;
		bool zeroWidth = (b.tl == e.tl && b.ad == e.ad);
		s = e;

		// Register replacement command
		b.ad += dif, e.ad += dif;
		if( bRegExp_ )
		{
			const unicode* line = edit_.getDoc().tl(b.tl);
			ulong expLen;
			unicode* expBuf = ExpandRepl( replPat, replPatLen, line, searcher_, &expLen );
			if( !expBuf )
			{
				replStr_.FreeWCMem( replPat );
				return;
			}
			// The command runs later: it must own the text.
			mcr.Add( new doc::Replace(b, e, expBuf, expLen, /*del=*/true) );
			dif -= e.ad - b.ad - (int)expLen;
			lastExpandedLen = expLen;
		}
		else
		{
			mcr.Add( new doc::Replace(b, e, replPat, replPatLen) );
			dif -= e.ad - b.ad - (int)replPatLen;
			lastExpandedLen = replPatLen;
		}
		// Zero-width match (e.g. ^): advance s by one to avoid infinite loop.
		if( zeroWidth )
		{
			if( s.ad < edit_.getDoc().len(s.tl) )
				s.ad++;
			else { s.tl++; s.ad = 0; }
		}
	}

	if( mcr.size() > 0 )
	{
		// Continuous replacement here
		edit_.getDoc().Execute( mcr );
		// Move cursor
		e.ad = b.ad + lastExpandedLen;
		if (noselection)
		{
			edit_.getCursor().MoveCur( e, false );
		}
		else
		{ // Re-select the text that was modified if needed.
			edit_.getCursor().MoveCur( oristt, false );
			edit_.getCursor().MoveCur( DPos(dend.tl, dend.ad+dif), true );
		}
		// close?
		End( IDOK );
	}

	TCHAR str[256+INT_DIGITS+1];
	LangManager::Format( str, countof(str), RzsString(IDS_REPLACEALLDONE).c_str(), (int)mcr.size() );
	MsgBox( str, RzsString(IDS_APPNAME).c_str(), MB_ICONINFORMATION );

	replStr_.FreeWCMem( replPat );
}
