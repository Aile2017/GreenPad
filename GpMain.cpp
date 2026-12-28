
#include "kilib/stdafx.h"
#include "rsrc/resource.h"
#include "GpMain.h"
#include "LangManager.h"
#include "GpProc.h"
#include "PcreSearch.h"
using namespace ki;
using namespace editwing;

//-------------------------------------------------------------------------
// Start new process
//-------------------------------------------------------------------------

static bool IsDriveRootDir(const Path& dir)
{
	return dir.len() == 3 && dir[1] == TEXT(':')
		&& (dir[2] == TEXT('\\') || dir[2] == TEXT('/'));
}

static void NormalizeDirForCommand(Path& dir)
{
	if( IsDriveRootDir(dir) )
		dir += TEXT('.');
	else
		dir.BeBackSlash(false);
}

static Path GetGreenPadDirForCommand()
{
	Path dir(Path::Exe);
	NormalizeDirForCommand(dir);
	return dir;
}

static Path GetGreenPadDirForPath()
{
	Path dir(Path::Exe);
	if( !IsDriveRootDir(dir) )
		dir.BeBackSlash(false);
	return dir;
}

static bool IsPathEnvironmentEntry(const TCHAR* entry)
{
	return entry[0]
		&& tolowerASCII(entry[0]) == TEXT('p')
		&& tolowerASCII(entry[1]) == TEXT('a')
		&& tolowerASCII(entry[2]) == TEXT('t')
		&& tolowerASCII(entry[3]) == TEXT('h')
		&& entry[4] == TEXT('=');
}

static TCHAR* BuildExternalProcessEnvironment()
{
	enum { PATH_EQ_LEN = 5 };

	LPTCH env = ::GetEnvironmentStrings();
	if( !env )
		return NULL;

	Path greenPadDir = GetGreenPadDirForPath();
	size_t gpLen = greenPadDir.len();
	size_t totalChars = 1; // Final double-NUL terminator
	bool hasPath = false;

	for( const TCHAR* p = env; *p; p += my_lstrlen(p) + 1 )
	{
		size_t len = my_lstrlen(p);
		if( IsPathEnvironmentEntry(p) )
		{
			hasPath = true;
			totalChars += PATH_EQ_LEN + gpLen + (len > PATH_EQ_LEN ? 1 + len - PATH_EQ_LEN : 0) + 1;
		}
		else
		{
			totalChars += len + 1;
		}
	}

	if( !hasPath )
		totalChars += PATH_EQ_LEN + gpLen + 1;

	TCHAR* out = (TCHAR*)HeapAlloc(GetProcessHeap(), 0, totalChars * sizeof(TCHAR));
	if( !out )
	{
		::FreeEnvironmentStrings(env);
		return NULL;
	}

	TCHAR* dst = out;
	bool wrotePath = false;
	for( const TCHAR* p = env; *p; p += my_lstrlen(p) + 1 )
	{
		size_t len = my_lstrlen(p);
		if( IsPathEnvironmentEntry(p) )
		{
			const TCHAR* oldPath = p + PATH_EQ_LEN;
			*dst++ = TEXT('P');
			*dst++ = TEXT('A');
			*dst++ = TEXT('T');
			*dst++ = TEXT('H');
			*dst++ = TEXT('=');
			for( const TCHAR* s = greenPadDir.c_str(); *s; ++s )
				*dst++ = *s;
			if( *oldPath )
			{
				*dst++ = TEXT(';');
				for( const TCHAR* s = oldPath; *s; ++s )
					*dst++ = *s;
			}
			*dst++ = TEXT('\0');
			wrotePath = true;
		}
		else
		{
			for( size_t i = 0; i <= len; ++i )
				*dst++ = p[i];
		}
	}

	if( !wrotePath )
	{
		*dst++ = TEXT('P');
		*dst++ = TEXT('A');
		*dst++ = TEXT('T');
		*dst++ = TEXT('H');
		*dst++ = TEXT('=');
		for( const TCHAR* s = greenPadDir.c_str(); *s; ++s )
			*dst++ = *s;
		*dst++ = TEXT('\0');
	}
	*dst++ = TEXT('\0');

	::FreeEnvironmentStrings(env);
	return out;
}

// If cmdLine starts with a bare "cmd" or "cmd.exe", store the full path of the
// system cmd.exe in path. Otherwise CreateProcess() would look for it in the
// GreenPad directory first.
static bool GetSystemCmdPath( const TCHAR* cmdLine, TCHAR (&path)[MAX_PATH] )
{
	static const TCHAR name[] = TEXT("cmd.exe");
	size_t i = 0;
	while( i < 7 && tolowerASCII(cmdLine[i]) == name[i] )
		++i;
	if( (i != 3 && i != 7)
	 || (cmdLine[i] != TEXT('\0') && cmdLine[i] != TEXT(' ') && cmdLine[i] != TEXT('\t')) )
		return false;

	const UINT len = ::GetSystemDirectory( path, countof(path) );
	if( len == 0 || len + 1 + countof(name) > countof(path) )
		return false;
	path[len] = TEXT('\\');
	my_lstrcpy( path + len + 1, name );
	return true;
}

BOOL CreateExternalProcess(
	LPTSTR cmdLine, BOOL inheritHandles, DWORD creationFlags,
	LPSTARTUPINFO startupInfo, LPPROCESS_INFORMATION processInfo)
{
	TCHAR* env = BuildExternalProcessEnvironment();
	DWORD flags = creationFlags;
	if( env )
		flags |= CREATE_UNICODE_ENVIRONMENT;

	TCHAR cmdPath[MAX_PATH];
	const TCHAR* app = GetSystemCmdPath( cmdLine, cmdPath ) ? cmdPath : NULL;
	BOOL ret = ::CreateProcess(
		app, cmdLine, NULL, NULL, inheritHandles, flags, env, NULL, startupInfo, processInfo);

	if( env )
		HeapFree(GetProcessHeap(), 0, env);
	return ret;
}

void BootNewProcess( const TCHAR* cmd = TEXT("") )
{
	String fcmd = TEXT("\"");
	fcmd += Path(Path::ExeName);
	fcmd += TEXT("\" ");
	fcmd += cmd;

	PROCESS_INFORMATION psi;
	STARTUPINFO         sti;
	::GetStartupInfo( &sti );
	if( ::CreateProcess( NULL, const_cast<TCHAR*>(fcmd.c_str()),
			NULL, NULL, 0, NORMAL_PRIORITY_CLASS, NULL, NULL,
			&sti, &psi ) )
	{
		::CloseHandle( psi.hThread );
		::CloseHandle( psi.hProcess );
	}
}

// True if this process runs with an elevated (administrator) token.
static bool isProcessElevated()
{
	bool elevated = false;
	HANDLE token;
	if( ::OpenProcessToken( ::GetCurrentProcess(), TOKEN_QUERY, &token ) )
	{
		TOKEN_ELEVATION te;
		DWORD cb = 0;
		if( ::GetTokenInformation( token, TokenElevation, &te, sizeof(te), &cb ) )
			elevated = (te.TokenIsElevated != 0);
		::CloseHandle( token );
	}
	return elevated;
}

static HMENU LoadLocalizedMainMenu(HINSTANCE hInst)
{
	HMENU hMenu = ::LoadMenu(hInst, MAKEINTRESOURCE(IDR_MAIN));
	if (hMenu)
		LangManager::Get().ApplyToMenu(hMenu);
	return hMenu;
}

static HMENU getDocTypeSubMenu(HWND hwnd) { return GetSubMenu( ::GetSubMenu(::GetMenu(hwnd),3),6 ); }

//-------------------------------------------------------------------------
// status bar control
//-------------------------------------------------------------------------

inline GpStBar::GpStBar()
	: lb_(2)
	, zoom_(100)
	, ro_(false)
{
	cs_buf_[0] = TEXT('\0');
	dt_buf_[0] = TEXT('\0');
	uni_buf_[0] = TEXT('\0');
}

inline void GpStBar::SetReadOnly( bool ro )
{
	ro_ = ro;
	if( ro_ )
		SendMsg( SB_SETTEXT, SBT_OWNERDRAW | RO_PART, reinterpret_cast<LPARAM>(TEXT("RO")) );
	else
		SetText( TEXT(""), RO_PART );
}

inline void GpStBar::SetCsText( const TCHAR* str )
{
	if( str )
		my_lstrkpy( cs_buf_, str );
	else
		cs_buf_[0] = TEXT('\0');
	SetText( cs_buf_, CS_PART );
}

inline void GpStBar::SetDocTypeText( const TCHAR* str )
{
	if( str )
		my_lstrcpys( dt_buf_, countof(dt_buf_), str );
	else
		dt_buf_[0] = TEXT('\0');
	SetText( dt_buf_, DT_PART );
}

inline void GpStBar::SetLbText( int lb )
{
	// SetText to line feed code display area
	static const TCHAR* const lbstr[] = {TEXT("CR"),TEXT("LF"),TEXT("CRLF")};
	SetText( lbstr[lb_=lb], LB_PART );
}

void GpStBar::SetUnicode( const unicode *uni )
{
	ulong cc = uni[0];
	if( isHighSurrogate(uni[0]) )
		cc = 0x10000 + ( ((uni[0]-0xD800)&0x3ff)<<10 ) + ( (uni[1]-0xDC00)&0x3ff );

	// Determine minimum even number of hex digits: 2, 4, or 6
	int digits = (cc <= 0xff) ? 2 : (cc <= 0xffff) ? 4 : 6;

	TCHAR buf[2+6+1]; // "U+" + up to 6 hex digits + NUL
	buf[0] = TEXT('U'); buf[1] = TEXT('+');
	for( int i = digits-1; i >= 0; --i )
	{
		TCHAR rem = (TCHAR)(cc & 15);
		buf[2+i] = (rem > 9) ? (rem-10) + TEXT('A') : rem + TEXT('0');
		cc >>= 4;
	}
	buf[2+digits] = TEXT('\0');
	my_lstrkpy( uni_buf_, buf );
	ApplyUniText();
}

void GpStBar::SetZoom( short z )
{
	zoom_ = z;
	TCHAR buf[INT_DIGITS+1 + 2];
	const TCHAR *b = Int2lStr(buf, z);
	buf[INT_DIGITS+2] = TEXT('\0');
	buf[INT_DIGITS+1] = TEXT('%');
	buf[INT_DIGITS+0] = TEXT(' ');
	SetText(b, GpStBar::ZOOM_PART);
}

int GpStBar::AutoResize( bool maximized )
{
	// Resize while ensuring character code display area
	int h = StatusBar::AutoResize( maximized );
	int w[7];
	w[6] = width();

	HDC dc = ::GetDC( hwnd() );
	// Measure with the font the status bar actually draws with (not the DC's
	// default system font), and add padding for the part borders/margins.
	// The average char width scales with both font and DPI.
	HFONT hfont = (HFONT)SendMsg( WM_GETFONT );
	HGDIOBJ oldfont = hfont ? ::SelectObject( dc, hfont ) : NULL;
	TEXTMETRIC tm;
	int pad = ::GetTextMetrics( dc, &tm ) ? tm.tmAveCharWidth : 8;
	SIZE s;
	if( ::GetTextExtentPoint( dc, TEXT("CRLF1M"), 6, &s ) )        // LB_PART
		w[5] = w[6] - s.cx - pad;
	else w[5] = w[6] - 50;
	if( ::GetTextExtentPoint( dc, TEXT("BBBWWW (100)"), 12, &s ) ) // CS_PART
		w[4] = w[5] - s.cx - pad;
	else w[4] = w[5] - 90;
	if( ::GetTextExtentPoint( dc, TEXT("U+100000"), 8, &s ) )      // UNI_PART
		w[3] = w[4] - s.cx - pad;
	else w[3] = w[4] - 60;
	if( ::GetTextExtentPoint( dc, TEXT("9999 %"), 6, &s ) )        // ZOOM_PART
		w[2] = w[3] - s.cx - pad;
	else w[2] = w[3] - 45;
	if( ::GetTextExtentPoint( dc, TEXT("Plain Text XX"), 13, &s ) ) // DT_PART
		w[1] = w[2] - s.cx - pad;
	else w[1] = w[2] - 90;
	if( ::GetTextExtentPoint( dc, TEXT(" RO"), 3, &s ) )            // RO_PART
		w[0] = w[1] - s.cx - pad;
	else w[0] = w[1] - 30;
	if( w[0] < width()/3 )
		w[0] = width()/3;
	if( w[0] > w[1] - 12 )
		w[0] = w[1] - 12;

	if( oldfont ) ::SelectObject( dc, oldfont );
	::ReleaseDC( hwnd(), dc );

	SetParts( countof(w), w );
	SetCsText( cs_buf_ );
	SetLbText( lb_ );
	SetReadOnly( ro_ );
	SetZoom( zoom_ );
	SetDocTypeText( dt_buf_ );
	ApplyUniText();
	return h;
}



//-------------------------------------------------------------------------
// dispatcher
//-------------------------------------------------------------------------

LRESULT GreenPadWnd::on_message( UINT msg, WPARAM wp, LPARAM lp )
{
	switch( msg )
	{
	case WM_DRAWITEM:
		{
			DRAWITEMSTRUCT *dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
			if( dis && dis->hwndItem == stb_.hwnd() && dis->itemID == GpStBar::RO_PART )
			{
				HBRUSH bg = ::CreateSolidBrush( RGB(255, 232, 232) );
				if( bg )
				{
					::FillRect( dis->hDC, &dis->rcItem, bg );
					::DeleteObject( bg );
				}
				else
				{
					::FillRect( dis->hDC, &dis->rcItem, reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1) );
				}
				HPEN pen = ::CreatePen( PS_SOLID, 1, RGB(220, 120, 120) );
				if( pen )
				{
					HPEN old = reinterpret_cast<HPEN>(::SelectObject(dis->hDC, pen));
					::MoveToEx( dis->hDC, dis->rcItem.left, dis->rcItem.top, NULL );
					::LineTo( dis->hDC, dis->rcItem.right-1, dis->rcItem.top );
					::LineTo( dis->hDC, dis->rcItem.right-1, dis->rcItem.bottom-1 );
					::LineTo( dis->hDC, dis->rcItem.left, dis->rcItem.bottom-1 );
					::LineTo( dis->hDC, dis->rcItem.left, dis->rcItem.top );
					::SelectObject( dis->hDC, old );
					::DeleteObject( pen );
				}
				::SetTextColor( dis->hDC, RGB(140, 30, 30) );
				::SetBkMode( dis->hDC, TRANSPARENT );
				const TCHAR *txt = reinterpret_cast<const TCHAR*>( dis->itemData );
				if( !txt || !*txt ) txt = TEXT("RO");
				::DrawText( dis->hDC, txt, -1, const_cast<RECT*>(&dis->rcItem),
					DT_CENTER | DT_VCENTER | DT_SINGLELINE );
				return TRUE;
			}
		}
		break;

	// Activation. Focus on EditCtrl.
	case WM_ACTIVATE:
		if( LOWORD(wp) != WA_INACTIVE )
			edit_.SetFocus();
		else
			CancelSecondStroke();
		break;

	// We check if the timestamp was changed when GreenPad's window
	// gets activated
	case WM_ACTIVATEAPP:
		if( cfg_.warnOnModified() && (BOOL)wp == TRUE )
			PostMessage(hwnd(), WMU_CHECKFILETIMESTAMP, 0, 0);
		return WndImpl::on_message( msg, wp, lp );

	// Resize. Move the child window appropriately.
	case WM_SIZE:
		if( wp==SIZE_MAXIMIZED || wp==SIZE_RESTORED )
		{
			int ht = stb_.AutoResize( wp==SIZE_MAXIMIZED );
			LayoutEditArea( LOWORD(lp), HIWORD(lp)-ht );
			if( readonly_ )
				InvalidateRect( hwnd(), NULL, TRUE );
			cfg_.RememberWnd(this);
		}
		break;

	case WM_MOUSEWHEEL:
		if( wp & MK_CONTROL )
		{
			short delta_zoom = (SHORT)HIWORD(wp) / 12;
			if(delta_zoom == 0)
				delta_zoom += (SHORT)HIWORD(wp) > 0 ? 1 : -1;
			on_setzoom( cfg_.GetZoom() + delta_zoom );
			return 0;
		}
		break;

	#ifdef PM_DPIAWARE
	case 0x02E0: // WM_DPICHANGED
		if( lp )
		{	// We need to set the font again so that it scales to
			// The new monitor DPI.
			edit_.getView().SetFont( CurrentVConfig(), cfg_.GetZoom() );

			// Resize the window to the advised RECT
			RECT *rc = reinterpret_cast<RECT *>(lp);
			::SetWindowPos( hwnd(), NULL,
				rc->left, rc->top, rc->right-rc->left, rc->bottom-rc->top,
				SWP_NOZORDER | SWP_NOACTIVATE);
		} break;
	#endif // PM_DPIAWARE

	// Move window
	case WM_MOVE:
		{
			RECT rc;
			getPos(&rc);
			cfg_.RememberWnd(this);
		}
		break;

	// System command. An end button.
	case WM_SYSCOMMAND:
		if( wp==SC_CLOSE || wp==SC_DEFAULT )
			on_exit();
		else
			return WndImpl::on_message( msg, wp, lp );
		break;

	// right-click menu, right-click menu
	case WM_CONTEXTMENU:
		if( reinterpret_cast<HWND>(wp) == edit_.hwnd() )
			::TrackPopupMenu(
				::GetSubMenu( ::GetMenu(hwnd()), 1 ), // Edit menu display, Edit menu display
				GetSystemMetrics(SM_MENUDROPALIGNMENT)|TPM_TOPALIGN|TPM_LEFTBUTTON|TPM_RIGHTBUTTON,
				static_cast<SHORT>(LOWORD(lp)), static_cast<SHORT>(HIWORD(lp)), 0, hwnd(), NULL );
		else
			return WndImpl::on_message( msg, wp, lp );
		break;

	// Menu gray-out processing, Menu gray-out processing
	case WM_INITMENU:
		CancelSecondStroke();
		// fall through
	case WM_INITMENUPOPUP:
		on_initmenu( reinterpret_cast<HMENU>(wp), msg==WM_INITMENUPOPUP );
		break;

	// Ｄ＆Ｄ
	case WM_DROPFILES:
		on_drop( reinterpret_cast<HDROP>(wp) );
		break;

	#ifndef NO_OLEDNDSRC
	case WM_NCRBUTTONDOWN: {
		if( wp == HTSYSMENU
		&& !isUntitled()
		&& coolDragDetect( hwnd(), /*pt=*/lp, WM_NCRBUTTONUP, PM_NOREMOVE )  )
		{
			// Allow dragging filename out of system tray with Right button.
			const unicode *fnu = filename_.ConvToWChar();
			if( fnu )
			{
				OleDnDSourceTxt doDrag( fnu, my_lstrlenW(fnu), DROPEFFECT_COPY );
				filename_.FreeWCMem(fnu);
			}
			break;
		}
	} return WndImpl::on_message( msg, wp, lp );

	#endif // NO_OLEDNDSRC

	// MRU
	case GPM_MRUCHANGED:
		SetupMRUMenu();
		break;

	// NOTIFY
	case WM_NOTIFY:
		if( wp == 1787 // Status Bar ID to check before[]
		&& (reinterpret_cast<NMHDR*>(lp))->code == NM_DBLCLK )
		{
			RECT rc;
			DWORD msgpos = GetMessagePos();
			POINT pt = { (short)LOWORD(msgpos), (short)HIWORD(msgpos) };
			ScreenToClient(stb_.hwnd(), &pt);
			if( stb_.SendMsg( SB_GETRECT, GpStBar::MAIN_PART, reinterpret_cast<LPARAM>(&rc) ) && PtInRect(&rc, pt) )
				on_jump();
			else if( stb_.SendMsg( SB_GETRECT, GpStBar::ZOOM_PART, reinterpret_cast<LPARAM>(&rc) ) && PtInRect(&rc, pt) )
				on_zoom();
			else if( stb_.SendMsg( SB_GETRECT, GpStBar::UNI_PART, reinterpret_cast<LPARAM>(&rc) ) && PtInRect(&rc, pt) )
				on_insertuni();
			else if( stb_.SendMsg( SB_GETRECT, GpStBar::CS_PART, reinterpret_cast<LPARAM>(&rc) ) && PtInRect(&rc, pt) )
				on_reopenfile();
		}
		break;

	case WMU_CHECKFILETIMESTAMP:
		if( !isUntitled()
		&&  old_filetime_.dwLowDateTime != 0
		&&  old_filetime_.dwHighDateTime != 0 )
		{
			FILETIME new_filetime = filename_.getLastWriteTime();
			if( ::CompareFileTime(&old_filetime_, &new_filetime) < 0 )
			{
				// Send Up click event in case the window was activated with a click.
				SendMessage(edit_.getView().hwnd(), WM_LBUTTONUP, 0, GetMessagePos());
				old_filetime_.dwLowDateTime=old_filetime_.dwHighDateTime=0;
				if( IDYES == MsgBox(RzsString(IDS_MODIFIEDOUT).c_str(), RzsString(IDS_APPNAME).c_str(), MB_YESNO) )
					on_refreshfile(); // Reload if asked.
				// Reset old time stamp either case.
				// Note: Timestamp must also be updated when Opening/Saving a file.
				old_filetime_ = filename_.getLastWriteTime();
			}
		}
		break;

	// others
	default:
		return WndImpl::on_message( msg, wp, lp );
	}

	return 0;
}

bool GreenPadWnd::on_cursorcommand( UINT id )
{
	view::Cursor& cur = edit_.getCursor();
	if( id < ID_CMD_DELCHAR )
	{
		const bool sel = 0 != (id & 1);
		switch( id & ~1U )
		{
		case ID_CMD_CURUP:        cur.Up( false, sel );        break;
		case ID_CMD_CURDOWN:      cur.Down( false, sel );      break;
		case ID_CMD_CURLEFT:      cur.Left( false, sel );      break;
		case ID_CMD_CURRIGHT:     cur.Right( false, sel );     break;
		case ID_CMD_CURUP3:       cur.Up( true, sel );         break;
		case ID_CMD_CURDOWN3:     cur.Down( true, sel );       break;
		case ID_CMD_WORDLEFT:     cur.Left( true, sel );       break;
		case ID_CMD_WORDRIGHT:    cur.Right( true, sel );      break;
		case ID_CMD_LINESTART:    cur.Home( false, sel );      break;
		case ID_CMD_LINEEND:      cur.End( false, sel );       break;
		case ID_CMD_FILESTART:    cur.Home( true, sel );       break;
		case ID_CMD_FILEEND:      cur.End( true, sel );        break;
		case ID_CMD_PAGEUP:       cur.PageUp( sel );           break;
		case ID_CMD_PAGEDOWN:     cur.PageDown( sel );         break;
		case ID_CMD_MATCHBRACE:   cur.GotoMatchingBrace( sel );break;
		case ID_CMD_SCREENTOP:    cur.ScreenTop( sel );        break;
		case ID_CMD_SCREENBOTTOM: cur.ScreenBottom( sel );     break;
		default: return false;
		}
		return true;
	}

	switch( id )
	{
	case ID_CMD_SCROLLUP:
	case ID_CMD_SCROLLDOWN:
		edit_.getView().SendMsg( WM_VSCROLL, id==ID_CMD_SCROLLUP ? SB_LINEUP : SB_LINEDOWN, 0 );
		return true;
	case ID_CMD_INSMODE: cur.SetInsMode( !cur.isInsMode() ); return true;
	}

	// These change the text. Cursor checks the read only mode too.
	if( readonly_ )
		return true;
	switch( id )
	{
	case ID_CMD_DELCHAR:     cur.Del( false );        break;
	case ID_CMD_DELCHARBACK: cur.DelBack( false );    break;
	case ID_CMD_DELWORD:     cur.Del( true );         break;
	case ID_CMD_DELWORDBACK: cur.DelBack( true );     break;
	case ID_CMD_DELLINE:     cur.DelLine();           break;
	case ID_CMD_INDENT:      cur.Tabulation( false ); break;
	case ID_CMD_UNINDENT:    cur.Tabulation( true );  break;
	default: return false;
	}
	return true;
}

bool GreenPadWnd::on_command( UINT id, HWND ctrl )
{
	if( edit_.getDoc().isBusy() ) return false;

	switch( id )
	{
	// Window
	case ID_CMD_NEXTWINDOW: on_nextwnd(); break;
	case ID_CMD_PREVWINDOW: on_prevwnd(); break;

	// File
	case ID_CMD_NEWFILE:    on_newfile();   break;
	case ID_CMD_OPENFILE:   on_openfile();  break;
	case ID_CMD_REOPENFILE: on_reopenfile();break;
	case ID_CMD_OPENELEVATED: on_openelevated(filename_); break;
	case ID_CMD_REFRESHFILE:on_refreshfile();break;
	case ID_CMD_SAVEFILE:
		if( !readonly_ ) on_savefile();
		break;
	case ID_CMD_SAVEFILEAS:
		if( !readonly_ ) on_savefileas();
		break;
	case ID_CMD_PRINT:      on_print();     break;
	case ID_CMD_PAGESETUP:  on_pagesetup(); break;
	case ID_CMD_SAVEEXIT:
		if( readonly_ ) { on_exit(); } else if(Save_showDlgIfNeeded()) on_exit();
		break;
	case ID_CMD_DISCARDEXIT: Destroy();     break;
	case ID_CMD_EXIT:       on_exit();      break;
	case ID_CMD_QUICKEXIT:  if(cfg_.useQuickExit()) on_exit();      break;

	// Edit
	case ID_CMD_UNDO:
		if( !readonly_ ) edit_.getDoc().Undo();
		break;
	case ID_CMD_REDO:
		if( !readonly_ ) edit_.getDoc().Redo();
		break;
	case ID_CMD_CUT:
		if( !readonly_ ) edit_.getCursor().Cut();
		break;
	case ID_CMD_COPY:       edit_.getCursor().Copy();           break;
	case ID_CMD_PASTE:
		if( !readonly_ ) edit_.getCursor().Paste();
		break;
	case ID_CMD_DELETE:
		if( !readonly_ && edit_.getCursor().isSelected() ){ edit_.getCursor().Del(false);};
		break;
	case ID_CMD_SELECTALL:  edit_.getCursor().Home(true,false);
	                        edit_.getCursor().End(true,true);   break;
	case ID_CMD_DATETIME:
		if( !readonly_ ) on_datetime();
		break;
	case ID_CMD_INSERTUNI:
		if( !readonly_ ) on_insertuni();
		break;
	case ID_CMD_ZOOMDLG:    on_zoom();                          break;
	case ID_CMD_ZOOMRZ:     on_setzoom( 100 );                  break;
	case ID_CMD_ZOOMUP:     on_setzoom( cfg_.GetZoom() + 10 );  break;
	case ID_CMD_ZOOMDN:     on_setzoom( cfg_.GetZoom() - 10 );  break;
	case ID_CMD_CHOOSEFONT: on_choosefont();                    break;
	case ID_CMD_EXFILTER:
		if( !readonly_ ) on_exfilter();
		break;
	case ID_CMD_DELENDLINE: if( !readonly_ ) edit_.getCursor().DelToEndline(false); break;
	case ID_CMD_DELSTALINE: if( !readonly_ ) edit_.getCursor().DelToStartline(false); break;
	case ID_CMD_DELENDFILE: if( !readonly_ ) edit_.getCursor().DelToEndline(true); break;
	case ID_CMD_DELSTAFILE: if( !readonly_ ) edit_.getCursor().DelToStartline(true); break;

	// Search
	case ID_CMD_FIND:       search_.ShowDlg();  break;
	case ID_CMD_FINDNEXT:   search_.FindNext(); break;
	case ID_CMD_FINDPREV:   search_.FindPrev(); break;
	case ID_CMD_JUMP:       on_jump(); break;
	case ID_CMD_EXTCMD:     on_extcmd();break;
	case ID_CMD_HELP:       on_help();break;
	case ID_CMD_OPENSELECTION: on_openselection(); break;
	case ID_CMD_SELECTIONLEN: on_showselectionlen(); break;

	// View
	case ID_CMD_NOWRAP:     edit_.getView().SetWrapType( wrap_=-1 ); break;
	case ID_CMD_WRAPWIDTH:  edit_.getView().SetWrapType( wrap_=cfg_.wrapWidth() ); break;
	case ID_CMD_WRAPWINDOW: edit_.getView().SetWrapType( wrap_=0 ); break;
	case ID_CMD_CONFIG:     on_config();    break;
	case ID_CMD_STATUSBAR:  on_statusBar(); break;
	case ID_CMD_SHOWLINENO: edit_.getView().ShowLineNo( showLN_=!showLN_ ); break;
	case ID_CMD_UNDERLINE:  edit_.getView().ShowUnderline( showUL_=!showUL_ ); break;
	case ID_CMD_READONLY:   SetReadOnly( !readonly_ ); break;

	// Help
	case ID_CMD_HELPABOUT: on_helpabout(); break;

	// DocType
	default: if( ID_CMD_CURUP <= id ) {
			return on_cursorcommand( id );
		} else if( ID_CMD_DOCTYPE <= id ) {
			on_doctype( id - ID_CMD_DOCTYPE );
			break;
		} else if( ID_CMD_MRU <= id ) {
			on_mru( id - ID_CMD_MRU );
			break;
		}

	// Default
		return false;
	}
	return true;
}

//-------------------------------------------------------------------------
// Key assignments (see docs/keymap-spec.md)
//-------------------------------------------------------------------------

static int GetKeyModifiers()
{
	return (::GetKeyState(VK_CONTROL) & 0x8000 ? KeyMap::KM_CTRL  : 0)
	     | (::GetKeyState(VK_SHIFT)   & 0x8000 ? KeyMap::KM_SHIFT : 0)
	     | (::GetKeyState(VK_MENU)    & 0x8000 ? KeyMap::KM_ALT   : 0);
}

static bool isModifierKey( WPARAM vk )
{
	return vk==VK_CONTROL || vk==VK_SHIFT || vk==VK_MENU
	    || vk==VK_LWIN || vk==VK_RWIN
	    || vk==VK_CAPITAL || vk==VK_NUMLOCK || vk==VK_SCROLL;
}

static Path GetKeyMapPath( const String& name )
{
	Path p( Path::Exe );
	p += TEXT("key\\");
	p += name;
	p += TEXT(".key");
	return p;
}

void GreenPadWnd::LoadKeyMap()
{
	const String& name = cfg_.GetKeyMap();
	if( name.len() && KeyMap::IsValidName( name.c_str() ) )
		keymapLoaded_ = keymap_.LoadFile( GetKeyMapPath( name ).c_str() );
}

void GreenPadWnd::ShowKeyMapErrors()
{
	const String& name = cfg_.GetKeyMap();
	if( name.len()==0 || (keymapLoaded_ && !keymap_.errors()) )
		return;

	TCHAR head[300];
	String msg;
	if( keymapLoaded_ )
	{
		LangManager::Format( head, countof(head), RzsString(IDS_KEYMAP_ERRORS).c_str(), keymap_.errors() );
		msg = head;
	}
	else
		msg = RzsString(IDS_KEYMAP_NOTFOUND).c_str();
	msg += TEXT("\n");
	if( KeyMap::IsValidName( name.c_str() ) )
		msg += GetKeyMapPath( name ).c_str();
	else
	{
		::lstrcpyn( head, name.c_str(), 100 );
		msg += TEXT("KeyMap=");
		msg += head;
	}
	msg += TEXT("\n");
	msg += keymap_.errorText();
	MsgBox( msg.c_str(), RzsString(IDS_APPNAME).c_str(), MB_OK|MB_ICONWARNING );
}

void GreenPadWnd::WaitSecondStroke( int mod, int vk )
{
	keyMod_ = mod;
	keyVk_  = vk;
	TCHAR text[KeyMap::KEYTEXT_MAX];
	KeyMap::GetPrefixText( mod, vk, text );
	stb_.SetText( text, GpStBar::MAIN_PART );
}

void GreenPadWnd::CancelSecondStroke()
{
	if( !keyVk_ )
		return;
	keyVk_ = 0;
	// Show the cursor position again
	const view::VPos *c, *s;
	edit_.getCursor().getCurPosUnordered( &c, &s );
	old_cur_ = DPos( (ulong)-1, 0 );
	on_move( *c, *s );
}

// Returns false if the message must be processed as usual.
bool GreenPadWnd::RunKeyCommand( UINT id, const MSG* msg )
{
	if( ID_CMD_CURUP<=id && id<=ID_CMD_SCROLLDOWN && msg->hwnd!=edit_.getView().hwnd() )
		return false; // Only when editing

	// Same as TranslateAccelerator(): update the menu, and do nothing
	// if the item is grayed.
	if( id )
	{
		HMENU menu = ::GetMenu( hwnd() );
		on_initmenu( menu, false );
		UINT state = ::GetMenuState( menu, id, MF_BYCOMMAND );
		if( state==(UINT)-1 || !(state & (MF_GRAYED|MF_DISABLED)) )
			SendMsg( WM_COMMAND, MAKEWPARAM(id, 1), 0 );
	}
	return true;
}

bool GreenPadWnd::TranslateKey( const MSG* msg )
{
	switch( msg->message )
	{
	case WM_LBUTTONDOWN:   case WM_RBUTTONDOWN:   case WM_MBUTTONDOWN:   case WM_XBUTTONDOWN:
	case WM_NCLBUTTONDOWN: case WM_NCRBUTTONDOWN: case WM_NCMBUTTONDOWN: case WM_NCXBUTTONDOWN:
		CancelSecondStroke();
		return false;
	case WM_KEYDOWN:
	case WM_SYSKEYDOWN:
		break;
	default:
		return false;
	}

	int vk = (int)msg->wParam;
	if( isModifierKey(vk) )
		return false;

	const bool repeated = 0 != (msg->lParam & 0x40000000);
#ifndef NO_IME
	// The IME does not get the second stroke
	if( vk==VK_PROCESSKEY && (keyVk_ || (repeated && keyIgnore_)) )
		vk = (int)::ImmGetVirtualKey( msg->hwnd );
#endif
	// Holding a key down must not enter or run more than one thing
	if( repeated && (keyVk_ || vk==keyIgnore_) )
		return true;
	keyIgnore_ = 0;

	const int mod = GetKeyModifiers();
	UINT id;
	if( keyVk_ )
	{
		const int mod1=keyMod_, vk1=keyVk_;
		CancelSecondStroke();
		if( msg->message==WM_KEYDOWN || !(mod & KeyMap::KM_ALT) )
		{
			keyIgnore_ = vk;
			if( vk!=VK_ESCAPE && keymap_.Find( mod1, vk1, vk, &id ) )
				RunKeyCommand( id, msg );
			return true;
		}
		// Alt+Something: menus...
	}

	if( keymap_.IsPrefix( mod, vk ) )
	{
		if( msg->hwnd!=edit_.getView().hwnd() )
			return false;
		WaitSecondStroke( mod, vk );
		return true;
	}
	return keymap_.Find( mod, vk, 0, &id ) && RunKeyCommand( id, msg );
}

bool GreenPadWnd::PreTranslateMessage( MSG* msg )
{
	// The second stroke comes before anything else, also in readonly mode
	if( keyVk_ || (keyIgnore_ && (msg->lParam & 0x40000000)
	&& (msg->message==WM_KEYDOWN || msg->message==WM_SYSKEYDOWN)) )
	{
		if( TranslateKey( msg ) )
			return true;
	}

	// Block text input in readonly mode
	if( readonly_ && (msg->hwnd == edit_.hwnd() || msg->hwnd == edit_.getView().hwnd()) )
	{
		if( msg->message == WM_KEYDOWN )
		{
			WPARAM vk = msg->wParam;
			// "Ctrl+Q" can be assigned to something else
			UINT cmd;
			const int mod = GetKeyModifiers();
			if( vk == VK_ESCAPE || (vk == 'Q'
			&& !keymap_.Find( mod, 'Q', 0, &cmd ) && !keymap_.IsPrefix( mod, 'Q' )) )
			{
				on_exit();
				return true; // consume message
			}
		}
		else if( msg->message == WM_CHAR )
		{
			// Block regular character input in readonly mode (except control chars)
			TCHAR ch = (TCHAR)msg->wParam;
			// Allow only control characters (Ctrl+C, etc.)
			if( ::GetKeyState(VK_CONTROL) & 0x8000 )
			{
				// Allow Ctrl+C (copy) and navigation
				return false;
			}
			// Block normal text input
			if( ch >= 32 && ch != 127 )
				return true; // consume message
		}
	}

	// A last resort ^^;
	if( search_.TrapMsg(msg) )
		return true;
	// Keyboard shortcut handling
	return TranslateKey( msg );
}



//-------------------------------------------------------------------------
// Command processing
//-------------------------------------------------------------------------

void GreenPadWnd::on_dirtyflag_change( bool )
{
	UpdateWindowName();
}

void GreenPadWnd::on_newfile()
{
	BootNewProcess();
}

void GreenPadWnd::on_openfile()
{
	Path fn;
	int  cs = 0;
	if( ShowOpenDlg( &fn, &cs ) )
		Open( fn, cs, true );
}

// Appends "<name> <version>" (or just "<name>" if the version is unknown)
// to out, one per line. Caller is responsible for only invoking this for a
// library that is actually present, so we never touch a DLL just to skip it.
static void AppendLibVersionLine( String& out, const TCHAR* name, bool hasVersion, const wchar_t* version )
{
	if( out.len() )
		out += TEXT("\r\n");
	out += name;
	if( hasVersion )
	{
		out += TEXT(" ");
		out += version;
	}
}

void GreenPadWnd::on_helpabout()
{
	// Crazy double macro so that an int define
	// Can be seen as a string
	#define SHARP(x) #x
	#define STR(x) SHARP(x)

	#if defined(UNICODE)
		#define UNIANSI TEXT(" (Unicode)")
	#elif defined(_MBCS)
		#define UNIANSI TEXT(" (MBCS)")
	#else
		#define UNIANSI TEXT(" (ANSI)")
	#endif

	#if defined(__clang__)
		#define COMPILER TEXT("LLVM Clang - ")  TEXT(STR(__clang_major__)) TEXT(".") TEXT(STR(__clang_minor__))
	#elif defined(__GNUC__)
		#define COMPILER TEXT( "GNU C Compiler - " __VERSION__ )
	#elif defined(_MSC_VER)
//		#define COMPILER TEXT("Visual C++ - ")  TEXT(STR(_MSC_VER))
		#define COMPILER TEXT("Visual C++ - ")  + (String)SInt2Str((_MSC_VER-600)/100).c_str() + TEXT(".") + SInt2Str(_MSC_VER%100).c_str() +
	#elif defined(__WATCOMC__)
		#define COMPILER TEXT("Open Watcom - ") TEXT(STR(__WATCOMC__))
	#elif defined(__BORLANDC__)
		#define COMPILER TEXT("Borland C++ - ") TEXT(STR(__BORLANDC__))
	#elif defined(__DMC__)
		#define COMPILER TEXT("Borland C++ - ") TEXT(STR(__DMC__))
	#elif defined(__INTEL_COMPILER)
		#define COMPILER TEXT("Borland C++ - ") TEXT(STR(__INTEL_COMPILER))
	#else
		//#error Unknown compiler, consider adding it to the list.
		#define COMPILER TEXT( "?\n" )
	#endif

	#if defined(UNICODE)
		#define TARGETOS TEXT("Windows NT")
	#elif defined(_MBCS)
		#define TARGETOS TEXT("Windows 9x")
	#else
		#define TARGETOS TEXT("Windows 9x")
	#endif

	#if defined(_M_AMD64) || defined(_M_X64) || defined(WIN64)
		// XP/NT5.1 is the first x64 version of Windows.
		#define TGVER TEXT(" 5.1")
	#elif defined(_M_IA64)
		// 2000/NT5.0 is the first IA64 version of Windows.
		#define TGVER TEXT(" 5.0+")
	#elif defined(_M_ARM64) || defined(_M_ARM)
		// 8/NT6.2 is the first ARM version of Windows.
		#define TGVER TEXT(" 6.2+")
	#else
		// Default to NT3.51/95 (I guess...)
		#define TGVER TEXT(" 3.51+")
	#endif

	#if defined(NO_OLEDNDSRC) && defined(NO_OLEDNDTAR)
		#define USEOLE TEXT(" ")
	#else
		#define USEOLE TEXT(" OLE ")
	#endif //OLE

	#if defined(_M_AMD64) || defined(_M_X64)
		#define PALT TEXT( " - x86_64" )
	#elif defined(_M_IA64)
		#define PALT TEXT( "- IA64" )
	#elif defined(_M_ARM64)
		#define PALT TEXT( " - ARM64" )
	#elif defined(_M_ARM)
		#define PALT TEXT( " - ARM" )
	#elif defined(_M_IX86)
		#define PALT TEXT( " - i386" )
	#elif defined(_M_ALPHA)
		#define PALT TEXT( " - Alpha" )
	#elif defined(_M_MRX000) || defined(_MIPS_)
		#define PALT TEXT( " - MIPS" )
	#elif defined(_M_PPC)
		#define PALT TEXT( " - PowerPC" )
	#endif
	// Show Help->About dialog box.
	struct AboutDlg A_FINAL: public DlgImpl {
		AboutDlg(HWND parent) : DlgImpl(IDD_ABOUTDLG), parent_( parent ) { GoModal(parent_); }
		void on_init() override
		{
			String s = RzsString(IDS_APPNAME).c_str();
			s += TEXT(" - ") TEXT( VER_FILEVERSIONSTR ) UNIANSI TEXT("\r\n")
			     COMPILER TEXT(" on ") TEXT( __DATE__ ) TEXT("\r\n")
			     TARGETOS TGVER USEOLE PALT TEXT("\r\n")
			     TEXT("Running on ");

			s += TEXT("Windows NT ");
			WORD osver = app().getOSVer();
			WORD osbuild = app().getOSBuild();
			s += SInt2Str( HIBYTE(osver) ).c_str(); s += TEXT(".");
			s += SInt2Str( LOBYTE(osver) ).c_str(); s += TEXT(".");
			s += SInt2Str( osbuild ).c_str();

			SetItemText(IDC_ABOUTSTR, s.c_str());

			// Optional libraries (charset detectors, regex engine).
			// Charset detection only ever uses one DLL at runtime, in priority
			// order chardet > uchardet > ced (see TextFileR::AutoDetection());
			// mirror that same short-circuit here so a lower-priority detector
			// DLL is never LoadLibrary'd just to populate this dialog.
			String libs;
			wchar_t ver[64];
			if( TextFileR::IsChardetAvailable() )
				AppendLibVersionLine( libs, TEXT("chardet"), TextFileR::GetChardetVersionStr(ver, countof(ver)), ver );
			else if( TextFileR::IsUchardetAvailable() )
				AppendLibVersionLine( libs, TEXT("uchardet"), TextFileR::GetUchardetVersionStr(ver, countof(ver)), ver );
			else if( TextFileR::IsCedAvailable() )
				AppendLibVersionLine( libs, TEXT("ced"), TextFileR::GetCedVersionStr(ver, countof(ver)), ver );

			if( PcreSearch::IsAvailable() )
				AppendLibVersionLine( libs, TEXT("PCRE2"), PcreSearch::GetVersionStr(ver, countof(ver)), ver );

			SetItemText(IDC_ABOUTLIBS, libs.c_str());

			SetItemText(IDC_ABOUTURL, RzsString(IDS_PROJECT_URL).c_str());
			SetCenter(hwnd(), parent_);
		}
		HWND parent_;
	} ahdlg (hwnd());

	#undef UNIANSI
	#undef COMPILER
	#undef TGVER
	#undef USEOLE
	#undef PALT
}

void GreenPadWnd::on_reopenfile()
{
	ReopenDlg dlg( charSets_, csi_, hwnd() );
	if( dlg.endcode() == IDOK )
	{	// User pressed OK
		csi_ = dlg.csi(); // Change current csi_
		if( !isUntitled() )
		{	// We have a file to reopen
			if( AskToSave() )
			{
				int cs = resolveCSI(csi_);
				OpenByMyself( filename_, cs, false );
			}
		}
		else
		{	// Simply update statusbar
			UpdateWindowName();
		}
	}
}

// Resolves a csi into a usable cs
int GreenPadWnd::resolveCSI(int csi) const
{
	return ( (UINT)csi >= 0xf0f00000 && (UINT)csi < 0xf1000000 )? csi & 0xfffff
	     : (0 < csi && csi < (int)charSets_.size())? charSets_[csi].ID: 0;
}
void GreenPadWnd::on_openelevated(const ki::Path& fn)
{
	// ExitProcess below kills this instance, so unsaved changes must be
	// dealt with first. Note: when called with filename_, saving an
	// untitled document here also updates fn (it aliases filename_).
	if( !AskToSave() )
		return;

	const view::VPos *cur, *sel;
	edit_.getCursor().getCurPosUnordered(&cur, &sel);
	int cp = resolveCSI(csi_);

	String cmdl  = TEXT( "-c"); cmdl += SInt2Str(cp).c_str();
	       cmdl += TEXT(" -l"); cmdl += SInt2Str(cur->tl+1).c_str();
	       cmdl += TEXT(" \""); cmdl += fn.c_str(); cmdl += TEXT("\"");

	TCHAR exename[MAX_PATH];
	Path::GetExeName( exename );

	HINSTANCE ret = ShellExecute(NULL, TEXT("runas"), exename, cmdl.c_str(), NULL, SW_SHOWNORMAL);
	if( (LONG_PTR)ret > 32 )
		::ExitProcess(0); // Dirty quick exit.
}
// Keeps cursor position...
// TODO: also set VPos so that it does not scroll...
void GreenPadWnd::on_refreshfile()
{
	if( !isUntitled() )
	{
		const view::VPos *cur, *sel;
		bool selected = edit_.getCursor().getCurPosUnordered(&cur, &sel);
		unsigned sline = cur->tl, scol = cur->ad;
		unsigned eline = sel->tl, ecol = sel->ad;
		int cp = resolveCSI(csi_);

		OpenByMyself(filename_, cp, false);
		if (selected) edit_.getCursor().MoveCur(DPos(eline, ecol), false);
		edit_.getCursor().MoveCur(DPos(sline, scol), selected);
	}
}

void GreenPadWnd::on_savefile()
{
	Save_showDlgIfNeeded();
}

void GreenPadWnd::on_savefileas()
{
	if( ShowSaveDlg() )
	{
		Save();
		ReloadConfig(); // Update display depending on document type
	}
}
BOOL GreenPadWnd::myPageSetupDlg(LPPAGESETUPDLG lppsd)
{
	return PageSetupDlg(lppsd);
}
void GreenPadWnd::on_pagesetup()
{
	PAGESETUPDLG psd;
	mem00(&psd, sizeof(psd));
	psd.lStructSize = sizeof(psd);
	// FIXME: use local units.
	psd.Flags = PSD_INTHOUSANDTHSOFINCHES|PSD_DISABLEORIENTATION|PSD_DISABLEPAPER|PSD_DISABLEPRINTER|PSD_MARGINS;
	psd.hwndOwner = hwnd();
	CopyRect(&psd.rtMargin, cfg_.PMargins());
	if( myPageSetupDlg(&psd) )
		cfg_.SetPrintMargins(&psd.rtMargin);
}

void GreenPadWnd::SetFontSizeforDC(LOGFONT *font, HDC hDC, int fsiz, int fx)
{
	font->lfWidth          = 0;
	font->lfHeight = -MulDiv(fsiz, ::GetDeviceCaps(hDC, LOGPIXELSY), 72);
	if(fx) font->lfWidth = -MulDiv(fx, ::GetDeviceCaps(hDC, LOGPIXELSX), 72);
}
void GreenPadWnd::on_print()
{
	doc::Document& d = edit_.getDoc();
	const unicode* buf;
	ulong len = 0;
	short procCopies = 0, totalCopies = 0;

	// Setup print dialog
	PRINTDLG thePrintDlg = { sizeof(thePrintDlg) };
	thePrintDlg.Flags = PD_RETURNDC | PD_NOPAGENUMS | PD_NOSELECTION | PD_HIDEPRINTTOFILE;
	thePrintDlg.nCopies = 1;
	thePrintDlg.hwndOwner = hwnd();
	thePrintDlg.hDevNames = NULL;
	thePrintDlg.hDevMode = NULL;

	if (PrintDlg(&thePrintDlg) == 0) {
		// cancelled
		return;
	}

	totalCopies = thePrintDlg.nCopies;

	// Adjusting the text displayed in the title
	// [FileName *] - GreenPad
	TCHAR name[1+MAX_PATH+6+32+1];
	GetTitleText( name );

	// Set DOCINFO structure
	DOCINFO di = { sizeof(DOCINFO) };
	di.lpszDocName = name;
	di.lpszOutput = (LPTSTR) NULL;
	di.lpszDatatype = (LPTSTR) NULL;
	di.fwType = 0;

	int nError = ::StartDoc(thePrintDlg.hDC, &di);
	if (nError == SP_ERROR)
	{
		TCHAR tmp[128];
		::wsprintf(tmp,TEXT("StartDoc Error #%d - please check printer."),::GetLastError());
		MsgBox(tmp, RzsString(IDS_APPNAME).c_str(), MB_OK|MB_TASKMODAL );
		return;
		// Handle the error intelligently
	}
	// Setup printing font.
	LOGFONT lf;
	memmove( &lf, &cfg_.vConfig().font, sizeof(lf) );
	SetFontSizeforDC(&lf, thePrintDlg.hDC, cfg_.vConfig().fontsize, cfg_.vConfig().fontwidth);
	HFONT printfont = ::CreateFontIndirect(&lf);
	HFONT oldfont = (HFONT)::SelectObject( thePrintDlg.hDC, printfont );

	::StartPage(thePrintDlg.hDC);

	// Get Printer Caps
	int cWidthPels, cHeightPels, cLineHeight;
	cWidthPels = ::GetDeviceCaps(thePrintDlg.hDC, HORZRES); // px
	cHeightPels = ::GetDeviceCaps(thePrintDlg.hDC, VERTRES);// px
	int logpxx = GetDeviceCaps(thePrintDlg.hDC, LOGPIXELSX);// px/in
	int logpxy = GetDeviceCaps(thePrintDlg.hDC, LOGPIXELSY);// px/in

	// Get Line height
	RECT rctmp = {0, 0, cWidthPels, cHeightPels};
	::DrawTextW(thePrintDlg.hDC, L"#", 1, &rctmp, DT_CALCRECT|DT_LEFT|DT_WORDBREAK|DT_EXPANDTABS|DT_EDITCONTROL);
	cLineHeight = rctmp.bottom-rctmp.top;

	// Convert config margins in Inches to pixels
	const RECT rcMargins = {
		(cfg_.PMargins()->left  * logpxx)/1000,
		(cfg_.PMargins()->top   * logpxy)/1000,
		(cfg_.PMargins()->right  * logpxx)/1000,
		(cfg_.PMargins()->bottom * logpxy)/1000,
	};
	const RECT rcFullPage = {
		rcMargins.left , rcMargins.top,
		cWidthPels - rcMargins.left - rcMargins.right,
		cHeightPels - rcMargins.top - rcMargins.bottom
	};
	RECT rcPrinter; // Mutates in the loop
	CopyRect(&rcPrinter, &rcFullPage);

	int nThisLineHeight, nChars = 0, nHi = 0, nLo = 0;
	const unicode* uStart;

	// Process with multiple copies
	#define myDTFLAGS DT_WORDBREAK|DT_NOCLIP|DT_EXPANDTABS|DT_NOPREFIX|DT_EDITCONTROL
	do {
		if( procCopies )
		{
			::StartPage(thePrintDlg.hDC);
			CopyRect(&rcPrinter, &rcFullPage);
		}
		// Print
		for( ulong e=d.tln(), dpStart=0; dpStart<e; )
		{
			len = d.len(dpStart);
			buf = d.tl(dpStart);
			if(!len)
			{	// Empty Line
				rcPrinter.top += cLineHeight;
				++dpStart;
			}
			else // non-empty line
			{
				CopyRect(&rctmp, &rcPrinter);
				nHi = len;
				nLo = 0;
				if(!nChars)
				{
					uStart = buf;
					nChars = len;
				}
				else
				{
					uStart += nChars;
					nHi = nChars = len-nChars;
				}

				while (nLo < nHi) { // Find maximum number of chars can be printed
					rctmp.top = rcPrinter.top;
					nThisLineHeight = ::DrawTextW(thePrintDlg.hDC, uStart, nChars, &rctmp, DT_CALCRECT|myDTFLAGS);
					if (rcPrinter.top+nThisLineHeight < rcPrinter.bottom)
						nLo = nChars;
					if (rcPrinter.top+nThisLineHeight > rcPrinter.bottom)
						nHi = nChars;
					if (nLo == nHi - 1)
						nChars = nHi = nLo;
					if (nLo < nHi)
						nChars = nLo + (nHi - nLo)/2;
				}
				rcPrinter.top += ::DrawTextW(thePrintDlg.hDC, uStart, nChars, &rcPrinter, myDTFLAGS);
				if(uStart+nChars == buf+len) // Line end
				{
					nChars = 0;
					++dpStart;
				}
			}

			// Turn to new page if needed
			if( (dpStart<e) && (rcPrinter.top + cLineHeight + 5 > rcPrinter.bottom) )
			{
				::EndPage(thePrintDlg.hDC);
				::StartPage(thePrintDlg.hDC);
				CopyRect(&rcPrinter, &rcFullPage);
			}
		}
		// EndPage Does not reset page attributes on NT/9x
		::EndPage(thePrintDlg.hDC);
	} while( ++procCopies < totalCopies );
	#undef myDTFLAGS

	// Close Printer
	::SelectObject(thePrintDlg.hDC, oldfont);
	::DeleteObject(printfont);
	::EndDoc(thePrintDlg.hDC);
	::DeleteDC(thePrintDlg.hDC);

	// Release.
	::GlobalFree(thePrintDlg.hDevNames);
	::GlobalFree(thePrintDlg.hDevMode);

}

void GreenPadWnd::on_exit()
{
	search_.SaveToINI();
	if( AskToSave() )
		Destroy();
}

void GreenPadWnd::on_initmenu( HMENU menu, bool editmenu_only )
{
	UINT gray_when_unselected = MF_BYCOMMAND|(edit_.getCursor().isSelected()? MF_ENABLED: MF_GRAYED);
	::EnableMenuItem( menu, ID_CMD_CUT,    readonly_ ? MF_BYCOMMAND|MF_GRAYED : gray_when_unselected );
	::EnableMenuItem( menu, ID_CMD_COPY,   gray_when_unselected );
	::EnableMenuItem( menu, ID_CMD_DELETE, readonly_ ? MF_BYCOMMAND|MF_GRAYED : gray_when_unselected);
	::EnableMenuItem( menu, ID_CMD_UNDO,   MF_BYCOMMAND|(readonly_ ? MF_GRAYED : (edit_.getDoc().isUndoAble()? MF_ENABLED: MF_GRAYED)) );
	::EnableMenuItem( menu, ID_CMD_REDO,   MF_BYCOMMAND|(readonly_ ? MF_GRAYED : (edit_.getDoc().isRedoAble()? MF_ENABLED: MF_GRAYED)) );
	::EnableMenuItem( menu, ID_CMD_PASTE,  MF_BYCOMMAND|(readonly_ ? MF_GRAYED : MF_ENABLED) );

	::EnableMenuItem( menu, ID_CMD_EXFILTER,  MF_BYCOMMAND|(readonly_ ? MF_GRAYED : MF_ENABLED) );
	if( editmenu_only )
	{
		LOGGER("GreenPadWnd::on_initmenu end (edit menu only)");
		return;
	}

	::EnableMenuItem( menu, ID_CMD_SAVEFILE, MF_BYCOMMAND|(readonly_ ? MF_GRAYED : (isUntitled() || edit_.getDoc().isModified() ? MF_ENABLED : MF_GRAYED)) );
	::EnableMenuItem( menu, ID_CMD_SAVEFILEAS, MF_BYCOMMAND|(readonly_ ? MF_GRAYED : MF_ENABLED) );
	::EnableMenuItem( menu, ID_CMD_SAVEEXIT, MF_BYCOMMAND|(readonly_ ? MF_GRAYED : MF_ENABLED) );
	// ::EnableMenuItem( menu, ID_CMD_REOPENFILE, MF_BYCOMMAND|(!isUntitled() ? MF_ENABLED : MF_GRAYED) );
	::EnableMenuItem( menu, ID_CMD_OPENELEVATED, MF_BYCOMMAND|MF_ENABLED );
	::EnableMenuItem( menu, ID_CMD_EXTCMD, MF_BYCOMMAND|(cfg_.extCmd().len()>0 ? MF_ENABLED : MF_GRAYED) );
	::EnableMenuItem( menu, ID_CMD_OPENSELECTION, MF_BYCOMMAND|MF_ENABLED );
	::EnableMenuItem( menu, ID_CMD_DATETIME, MF_BYCOMMAND|(readonly_ ? MF_GRAYED : MF_ENABLED) );
	::EnableMenuItem( menu, ID_CMD_INSERTUNI, MF_BYCOMMAND|(readonly_ ? MF_GRAYED : MF_ENABLED) );

	::CheckMenuItem( menu, ID_CMD_NOWRAP, MF_BYCOMMAND|(wrap_==-1?MF_CHECKED:MF_UNCHECKED));
	::CheckMenuItem( menu, ID_CMD_WRAPWIDTH, MF_BYCOMMAND|(wrap_>0?MF_CHECKED:MF_UNCHECKED));
	::CheckMenuItem( menu, ID_CMD_WRAPWINDOW, MF_BYCOMMAND|(wrap_==0?MF_CHECKED:MF_UNCHECKED));
	::CheckMenuItem( menu, ID_CMD_STATUSBAR, cfg_.showStatusBar()?MF_CHECKED:MF_UNCHECKED );
	::CheckMenuItem( menu, ID_CMD_SHOWLINENO, showLN_ ? MF_CHECKED : MF_UNCHECKED );
	::CheckMenuItem( menu, ID_CMD_UNDERLINE, showUL_ ? MF_CHECKED : MF_UNCHECKED );
	::CheckMenuItem( menu, ID_CMD_READONLY, readonly_ ? MF_CHECKED : MF_UNCHECKED );

	LOGGER("GreenPadWnd::on_initmenu end (full init)");
}

void GreenPadWnd::on_drop( HDROP hd )
{
	UINT iMax = ::myDragQueryFile( hd, 0xffffffff, NULL, 0 );
	for( UINT i=0; i<iMax; ++i )
	{
		// Get length of the i string for array size.
		UINT len = ::myDragQueryFile( hd, i, NULL, 0)+1;
		len = Max(len, (UINT)MAX_PATH); // ^ the Above may fail on NT3.1
		TCHAR *str = (TCHAR *)TS.alloc( sizeof(TCHAR) * len );
		if( str )
		{
			::myDragQueryFile( hd, i, str, len );
			Open( str, AutoDetect );
			TS.freelast( str, sizeof(TCHAR) * len );
		}
	}
	::DragFinish( hd );
}

void GreenPadWnd::on_jump()
{
	const view::VPos *cur, *sel;
	edit_.getCursor().getCurPosUnordered(&cur, &sel);
	struct JumpDlg A_FINAL: public DlgImpl {
		JumpDlg( HWND w, int cur_line, int cur_col )
			: DlgImpl( IDD_JUMP )
			, LineNo ( cur_line )
			, ColNo  ( cur_col  )
			, w_( w )
			{ GoModal(w); }
		void on_init() override
		{
			SetCenter(hwnd(),w_); ::SetFocus(item(IDC_LINEBOX));
		}
		bool on_ok() override
		{
			// Jump to <+/->LINE,<+/->COLUMN
			// Use + or - for relative movement.
			TCHAR str[64], *pcol=NULL;
			::GetWindowText( item(IDC_LINEBOX), str, countof(str) );
			for( TCHAR *p=str; *p ;p++  )
			{
				if( *p == TEXT(',') )
				{
					*p = TEXT('\0'); // NULL separator
					pcol = ++p;
					break;
				}
			}
			if( *str != TEXT(',') )
				LineNo = newnumber( LineNo, str );

			if( pcol )
				ColNo = newnumber( ColNo, pcol );
			else
				ColNo = 1; // Set column number to 1 if undef.
			return true;
		}
		int newnumber( int number, const TCHAR *str )
		{
			if( str[0] == TEXT('+') || str[0] == TEXT('-'))
			{
				number += String::GetInt(str); // relative
				// prevent warparound for relative movements
				if( number <= 0 ) number = 1;
			}
			else
			{
				number = String::GetInt(str);
			}
			return number;
		}

		int LineNo;
		int ColNo;
		HWND w_;
	} dlg( hwnd(), cur->tl+1, cur->ad+1 );

	if( IDOK == dlg.endcode() )
		edit_.getCursor().MoveCur( DPos(dlg.LineNo-1, dlg.ColNo-1), false );
}

void GreenPadWnd::on_openselection()
{
#define isAbsolutePath(x) ( (x)[0] == L'\\' || ((x)[0] && (x)[1] == L':') )
	// Get the current cursor line text (no selection required).
	const view::VPos *cur, *sel;
	edit_.getCursor().getCurPosUnordered(&cur, &sel);
	const unicode* line = edit_.getDoc().tl( cur->tl );
	if( !line ) return;

	// URL check — scan for http(s):// or ftp(s):// and open with shell.
	{
		static const unicode* kUrlPrefixes[] = {
			L"https://", L"http://", L"ftps://", L"ftp://", nullptr
		};
		const unicode* url_start = nullptr;
		for( int pi = 0; kUrlPrefixes[pi] && !url_start; ++pi )
		{
			size_t plen = my_lstrlenW( kUrlPrefixes[pi] );
			for( const unicode* p = line; *p; ++p )
			{
				if( *p == kUrlPrefixes[pi][0] )
				{
					bool match = true;
					for( size_t k = 1; k < plen && match; ++k )
						match = (p[k] == kUrlPrefixes[pi][k]);
					if( match ) { url_start = p; break; }
				}
			}
		}
		if( url_start )
		{
			size_t ulen = 0;
			while( url_start[ulen] && url_start[ulen] != L' ' && url_start[ulen] != L'\t'
			    && url_start[ulen] != L'\r' && url_start[ulen] != L'\n' )
				++ulen;
			String url;
			for( size_t i = 0; i < ulen; ++i ) url += url_start[i];
			ShellExecute(NULL, TEXT("open"), url.c_str(), NULL, NULL, SW_SHOWNORMAL);
			return;
		}
	}

	// Tag jump: scan for "file:linenum" (grep) or "file(linenum)" (MSVC).
	// Drive-letter colons (e.g. C:\) are skipped because the char after ':' is '\', not a digit.
	const unicode* sep = nullptr;
	for( const unicode* p = line; *p; ++p )
	{
		if( (*p == L':' || *p == L'(') && p[1] >= L'0' && p[1] <= L'9' )
		{
			sep = p;
			break;
		}
	}
	if( !sep )
	{
		// No "file:linenum" pattern. Try to find a plain file path in the line.
		const unicode* pathStart = line;
		while( *pathStart == L' ' || *pathStart == L'\t' ) ++pathStart;

		// Look for ':' that is not a drive-letter colon (e.g. C:\).
		const unicode* colon = nullptr;
		for( const unicode* p = pathStart; *p; ++p )
		{
			if( *p == L':' && p[1] != L'\\' && p[1] != L'/' )
			{
				colon = p;
				break;
			}
		}

		// Candidate path: portion before the colon, or the whole trimmed line if no colon.
		String filepath;
		if( colon )
		{
			size_t pathLen = (size_t)(colon - pathStart);
			if( pathLen == 0 ) return;
			for( size_t i = 0; i < pathLen; ++i ) filepath += pathStart[i];
		}
		else
		{
			const unicode* pathEnd = pathStart;
			while( *pathEnd && *pathEnd != L'\r' && *pathEnd != L'\n' ) ++pathEnd;
			while( pathEnd > pathStart && (pathEnd[-1] == L' ' || pathEnd[-1] == L'\t') ) --pathEnd;
			size_t pathLen = (size_t)(pathEnd - pathStart);
			if( pathLen == 0 ) return;
			for( size_t i = 0; i < pathLen; ++i ) filepath += pathStart[i];
		}

		String resolvedPath;
		if( !isAbsolutePath( filepath.c_str() ) )
		{
			Path d;
			if( filename_.len() )
				(d = filename_).BeDirOnly().BeBackSlash(true);
			else
				d = Path(Path::Cur);
			resolvedPath += d.c_str();
		}
		resolvedPath += filepath.c_str();

		if( ::GetFileAttributesW(resolvedPath.c_str()) == INVALID_FILE_ATTRIBUTES ) return;

		String cmd = TEXT("\"");
		cmd += resolvedPath.c_str();
		cmd += TEXT("\"");
		BootNewProcess( cmd.c_str() );
		return;
	}

	// Extract path (left of separator) and line number (right of separator).
	// Trim leading whitespace / non-path chars from the left.
	const unicode* pathStart = line;
	while( *pathStart == L' ' || *pathStart == L'\t' ) ++pathStart;

	// Copy path.
	size_t pathLen = (size_t)(sep - pathStart);
	if( pathLen == 0 ) return;
	String filepath;
	for( size_t i = 0; i < pathLen; ++i ) filepath += pathStart[i];

	// Parse line number.
	const unicode* numPtr = sep + 1;
	int linenum = 0;
	while( *numPtr >= L'0' && *numPtr <= L'9' )
		linenum = linenum * 10 + (*numPtr++ - L'0');
	if( linenum <= 0 ) return;

	// Close paren for MSVC format — ignore, already past it.

	// Resolve relative path against the current file's directory.
	String resolvedPath;
	if( !isAbsolutePath( filepath.c_str() ) )
	{
		Path d;
		if( filename_.len() )
			(d = filename_).BeDirOnly().BeBackSlash(true);
		else
			d = Path(Path::Cur);
		resolvedPath += d.c_str();
	}
	resolvedPath += filepath.c_str();

	// Launch new process: GreenPad.exe -l{linenum} "path"
	String cmd = TEXT("-l");
	cmd += SInt2Str(linenum).c_str();
	cmd += TEXT(" \"");
	cmd += resolvedPath.c_str();
	cmd += TEXT("\"");
	BootNewProcess( cmd.c_str() );
#undef isAbsolutePath
}
void GreenPadWnd::on_showselectionlen()
{
	const view::VPos *a, *b;
	edit_.getCursor().getCurPos(&a, &b);
	ulong len = edit_.getDoc().getRangeLength(*a, *b);
	TCHAR buf[ULONG_DIGITS+1];
	if( stb_.isVisible() )
		stb_.SetText( Ulong2lStr(buf, len) );
	else
		MsgBox( Ulong2lStr(buf, len), TEXT("Length in UTF-16 chars") );
}

void GreenPadWnd::on_extcmd()
{
	on_external_exe_start( cfg_.extCmd() );
}
void GreenPadWnd::on_help()
{
	on_external_exe_start( cfg_.helpCmd() );
}
void GreenPadWnd::on_external_exe_start(const Path &g)
{
	if( g.len() != 0 )
	{
		Path d;
		Path gdir = GetGreenPadDirForCommand();
		if( filename_.len() )
			(d = filename_).BeDirOnly();
		else
			d = Path(Path::Cur);
		NormalizeDirForCommand(d);

		String fcmd;
		for( size_t i=0, e=g.len(); i<e; ++i )
		{
			if( g[i]==TEXT('%') )
			{
				if( g[i+1]==TEXT('1') || g[i+1]==TEXT('D') ) // '1' for bkwd compat
					++i, fcmd += d; // File's file path only
				else if( g[i+1]==TEXT('F') ) // Full file path+name
					++i, fcmd += filename_;
				else if( g[i+1]==TEXT('N') ) // File name only
					++i, fcmd += filename_.name();
				else if( g[i+1]==TEXT('G') ) // GreenPad.exe directory
					++i, fcmd += gdir;
				else if( g[i+1]==TEXT('S') ) // Current selection
					++i, fcmd += edit_.getCursor().getSelectedStr().get();
			}
			else
			{
				fcmd += g[i];
			}
		}

		PROCESS_INFORMATION psi;
		STARTUPINFO         sti = {sizeof(STARTUPINFO)};
		//sti.dwFlags = STARTF_USESHOWWINDOW;
		//sti.wShowWindow = SW_SHOWNORMAL;
		if( CreateExternalProcess(
				const_cast<TCHAR*>(fcmd.c_str()),
				FALSE, NORMAL_PRIORITY_CLASS, &sti, &psi ) )
		{
			::CloseHandle( psi.hThread );
			::CloseHandle( psi.hProcess );
		}
	}
}

void GreenPadWnd::on_datetime()
{
	String g = cfg_.dateFormat();

	TCHAR buf[255]=TEXT(""), tmp[255]=TEXT("");
	const TCHAR *lpFormat = g.len()?const_cast<TCHAR*>(g.c_str()):TEXT("HH:mm yyyy/MM/dd");

	::GetTimeFormat
		( LOCALE_USER_DEFAULT, 0, NULL, lpFormat, buf, countof(buf));
	::GetDateFormat
		( LOCALE_USER_DEFAULT, 0, NULL, buf, tmp,countof(tmp));

	edit_.getCursor().Input( tmp, my_lstrlen(tmp) );
}

void GreenPadWnd::on_insertuni()
{
	struct InsertUnicode A_FINAL: public DlgImpl {
		InsertUnicode(HWND w) : DlgImpl(IDD_JUMP), utf32_(0xffffffff), w_(w) { GoModal(w); }
		void on_init() override
		{
			SetCenter( hwnd(), w_ );
			SetItemText( IDC_LINLABEL, TEXT("&U+") );
			SetItemText( IDOK, RzsString(IDS_INSSERT).c_str() );
			SetText( RzsString(IDS_INSERTUNI).c_str() );

			::SetFocus(item(IDC_LINEBOX));
		}
		bool on_ok() override
		{
			TCHAR str[32]; str[0] = TEXT('\0');
			::GetWindowText( item(IDC_LINEBOX), str, countof(str) );
			if( !*str )
				return true;
			if( str[0] == TEXT('.') )
				// .decimal
				utf32_ = String::GetInt(str+1);
			else if( str[0] == TEXT('o') || str[0] == TEXT('O') )
				// Octal
				utf32_ = Octal2Ulong(str+1);
			else
				// heXadecimal (default)
				utf32_ = Hex2Ulong( str + (str[0] == TEXT('x') || str[0] == TEXT('X')) );

			return true;
		}
		qbyte utf32_;
		HWND w_;
	} dlg(hwnd());

	if( IDOK == dlg.endcode() && dlg.utf32_ != 0xffffffff )
	{
		edit_.getCursor().InputUTF32( dlg.utf32_ );
	}
}

// Show zoom dialog
void GreenPadWnd::on_zoom()
{
	struct ZoomDlg A_FINAL: public DlgImpl {
		ZoomDlg(HWND w, short zoom) : DlgImpl(IDD_JUMP), zoom_(zoom), w_(w) { GoModal(w); }
		void on_init() override
		{
			SetCenter( hwnd(), w_ );
			SetItemText( IDC_LINLABEL, TEXT("") );
			SetItemText( IDOK, /**/ TEXT("OK") );
			SetText( RzsString(IDS_ZOOMPC).c_str() );
			SetItemText( IDC_LINEBOX, SInt2Str(zoom_).c_str() );

			HWND ed = item(IDC_LINEBOX);
			::SetFocus(ed);
			::SendMessage(ed, EM_SETSEL, 0, -1);
		}
		bool on_ok() override
		{
			TCHAR str[16]; str[0] = TEXT('\0');
			::GetWindowText( item(IDC_LINEBOX), str, countof(str) );
			if( !*str ) { zoom_ = 100; return true; }
			zoom_ = String::GetInt(str);
			return true;
		}
		short zoom_;
		HWND w_;
	} dlg(hwnd(), cfg_.GetZoom());

	short zoom = dlg.zoom_;
	if( IDOK == dlg.endcode() && zoom != cfg_.GetZoom() )
	{
		on_setzoom( zoom );
	}
}


void GreenPadWnd::on_setzoom( short zoom )
{
	zoom = Clamp((short)0, zoom, (short)990);
	edit_.getView().SetFont( CurrentVConfig(), zoom );
	cfg_.SetZoom( zoom );
	stb_.SetZoom( zoom );
}

// ChooseFont shows family names in its combo (e.g. "游ゴシック"), but GDI
// typeface names include the style suffix (e.g. "游ゴシック Light").
// Passing the typeface name to CF_INITTOLOGFONTSTRUCT fails because the combo
// has no entry for "游ゴシック Light".
// Fix: strip known style words from the end of the face name to recover the
// family name, then probe EnumFontFamiliesEx with the family name to get the
// correct lfCharSet for the Script filter.
static bool IsFontStyleWord( const WCHAR* word )
{
	static const WCHAR* const kStyles[] = {
		L"Thin", L"ExtraLight", L"UltraLight", L"Light",
		L"Regular", L"Normal", L"Roman", L"Medium",
		L"SemiBold", L"DemiBold", L"Bold",
		L"ExtraBold", L"UltraBold", L"Black", L"Heavy",
		L"Italic", L"Oblique",
		nullptr
	};
	for( int i = 0; kStyles[i]; ++i )
		if( lstrcmpiW(word, kStyles[i]) == 0 ) return true;
	return false;
}

static void NormalizeFontFamilyName( WCHAR* family )
{
	if( !family || !family[0] ) return;
	for(;;) {
		WCHAR* lastSpace = nullptr;
		for( WCHAR* p = family; *p; ++p )
			if( *p == L' ' ) lastSpace = p;
		if( !lastSpace || !IsFontStyleWord(lastSpace + 1) ) break;
		*lastSpace = L'\0';
	}
}

static int CALLBACK GetFontCharsetProc(
	const LOGFONT* lf, const TEXTMETRIC*, DWORD, LPARAM lParam )
{
	*reinterpret_cast<BYTE*>(lParam) = lf->lfCharSet;
	return 0;
}

void GreenPadWnd::on_choosefont()
{
	LOGFONT lf = cfg_.vConfig().font;
	short sz = cfg_.vConfig().fontsize;

	HDC hdc = ::GetDC( hwnd() );
	lf.lfHeight = -MulDiv( sz, ::GetDeviceCaps(hdc, LOGPIXELSY), 72 );

	if( lf.lfFaceName[0] )
	{
		// Strip trailing style words to get the family name ChooseFont shows.
		WCHAR family[LF_FACESIZE];
		my_lstrcpysW( family, LF_FACESIZE, lf.lfFaceName );
		NormalizeFontFamilyName( family );
		my_lstrcpys( lf.lfFaceName, LF_FACESIZE, family );

		// Probe the actual GDI charset so the Script filter matches correctly.
		LOGFONT query = {};
		query.lfCharSet = DEFAULT_CHARSET;
		my_lstrcpys( query.lfFaceName, LF_FACESIZE, family );
		BYTE cs = DEFAULT_CHARSET;
		::EnumFontFamiliesEx( hdc, &query, GetFontCharsetProc, (LPARAM)&cs, 0 );
		lf.lfCharSet = cs;
	}
	::ReleaseDC( hwnd(), hdc );

	CHOOSEFONT cf = {};
	cf.lStructSize = sizeof(cf);
	cf.hwndOwner   = hwnd();
	cf.lpLogFont   = &lf;
	cf.Flags       = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT;

	if( !ChooseFont(&cf) ) return;

	BYTE flags = static_cast<BYTE>(
		  (lf.lfItalic    ? 1 : 0)
		| (lf.lfUnderline ? 2 : 0)
		| (lf.lfStrikeOut ? 4 : 0) );
	NormalizeFontFamilyName( lf.lfFaceName );
	cfg_.SetTempFont( lf.lfFaceName, static_cast<short>(cf.iPointSize / 10),
	                  lf.lfCharSet, lf.lfWeight, flags, lf.lfQuality );
	edit_.getView().SetFont( CurrentVConfig(), cfg_.GetZoom() );
}

void GreenPadWnd::on_doctype( int no )
{
	if( HMENU m = getDocTypeSubMenu( hwnd() ) )
	{
		cfg_.SetDocTypeByMenu( no, m );
		ReloadConfig( true );
	}
}

void GreenPadWnd::on_config()
{
	if( cfg_.DoDialog(*this) )
	{
		SetupSubMenu();
		SetupMRUMenu();
		ReloadConfig(false);
	}
}
static void MyShowWnd( HWND wnd )
{
	if( ::IsIconic(wnd) )
		::ShowWindow( wnd, SW_RESTORE );
	::BringWindowToTop( wnd );
}

void GreenPadWnd::on_nextwnd()
{
	if( HWND next = ::FindWindowEx( NULL, hwnd(), className_, NULL ) )
	{
		int i=0;;
		HWND last=next, pos=NULL;
		while( last != NULL && i++ < 1024 )
			last = ::FindWindowEx( NULL, pos=last, className_, NULL );
		if( pos != next )
			::SetWindowPos( hwnd(), pos,
				0, 0, 0, 0, SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW );
		MyShowWnd( next );
	}
}

void GreenPadWnd::on_prevwnd()
{
	HWND pos=NULL, next=::FindWindowEx( NULL,NULL,className_,NULL );
	int i=0;
	if( next==hwnd() )
	{
		while( next != NULL && i++ < 1024 )
			next = ::FindWindowEx( NULL,pos=next,className_,NULL );
		if( pos!=hwnd())
			MyShowWnd( pos );
	}
	else
	{
		while( next!=hwnd() && next!=NULL && i++ < 1024)
			next = ::FindWindowEx( NULL,pos=next,className_,NULL );
		if( next!=NULL )
			MyShowWnd( pos );
	}
}

void GreenPadWnd::on_statusBar()
{
	stb_.SetStatusBarVisible( !stb_.isStatusBarVisible() );
	cfg_.ShowStatusBarSwitch();

	WINDOWPLACEMENT wp;
	wp.length = sizeof(wp);
	::GetWindowPlacement( hwnd(), &wp );
	if( wp.showCmd != SW_MINIMIZE )
	{
		const int ht = stb_.AutoResize( wp.showCmd == SW_MAXIMIZE );
		RECT rc;
		getClientRect(&rc);
		LayoutEditArea( rc.right, rc.bottom-ht );
		if( readonly_ )
			InvalidateRect( hwnd(), NULL, TRUE );
	}
}

void GreenPadWnd::on_move( const DPos& c, const DPos& s )
{
	static int busy_cnt = 0;
	if( !stb_.isVisible() )
		return;
	if( edit_.getDoc().isBusy() && ((++busy_cnt)&0xff) )
		return;

	if( c == old_cur_ && s == old_sel_ )
		return; // Nothing to do

	if( c == s )
	{
		// Update U+XXXXh text in the StatusBar.
		const unicode* su = edit_.getDoc().tl(c.tl);
		if( c.ad == edit_.getDoc().len(c.tl) )
		{
			if( c.tl + 1 < edit_.getDoc().tln() )
			{
				// End of line: show the line break character code.
				// CR=U+000D, LF=U+000A, CRLF shows U+000D
				static const unicode lb_chars[] = { 0x000D, 0x000A, 0x000D };
				unicode lb_uni[2] = { lb_chars[lb_], 0 };
				stb_.SetUnicode( lb_uni );
			}
			else
			{
				// End of file: clear the unicode display
				stb_.SetText( TEXT(""), GpStBar::UNI_PART );
			}
		}
		else
		{
			stb_.SetUnicode( su+c.ad );
		}
	}
	else
	{
		TCHAR buf[ULONG_DIGITS+1];
		ulong N = s.tl == c.tl
			? Max(c.ad, s.ad) - Min(c.ad, s.ad)
			: Max(c.tl, s.tl) - Min(c.tl, s.tl);
		stb_.SetText( Ulong2lStr(buf, N), GpStBar::UNI_PART );
	}

	old_cur_ = c;
	old_sel_ = s;

	ulong cad = c.ad;
	if( ! cfg_.countByUnicode() )
	{
		// ShiftJIS style byte count
		const unicode* cu = edit_.getDoc().tl(c.tl);
		const uint tab = NZero(cfg_.vConfig().tabstep);
		cad = 0;
		for( ulong i=0; i<c.ad; ++i )
			if( cu[i] == L'\t' )
				cad = (cad/tab+1)*tab;
			else if( cu[i]<0x80 || (0xff60<=cu[i] && cu[i]<=0xff9f) )
				cad = cad + 1;
			else
				cad = cad + 2;
	}

	TCHAR str[ULONG_DIGITS*4 + 10], *end = str;
	TCHAR tmp[ULONG_DIGITS+1];
	end = my_lstrkpy( str, Ulong2lStr(tmp, c.tl+1) );
	*end++ = TEXT(',');
	end = my_lstrkpy( end, Ulong2lStr(tmp, cad+1) );
	*end = TEXT('\0');
	if( c != s )
	{
		ulong sad = s.ad;
		if( ! cfg_.countByUnicode() )
		{
			// ShiftJIS style byte count
			const unicode* su = edit_.getDoc().tl(s.tl);
			sad = 0;
			for( ulong i=0; i<s.ad; ++i )
				sad += su[i]<0x80 || (0xff60<=su[i] && su[i]<=0xff9f) ? 1 : 2;
		}
		end = my_lstrkpy( end, TEXT(" - ") );
		end = my_lstrkpy( end, Ulong2lStr(tmp, s.tl+1) );
		*end++ = TEXT(',');
		end = my_lstrkpy( end, Ulong2lStr(tmp, sad+1) );
		*end = TEXT('\0');
	}
	stb_.SetText( str );
}

//-------------------------------------------------------------------------
// utility
//-------------------------------------------------------------------------

void GreenPadWnd::JumpToLine( ulong ln )
{
	edit_.getCursor().MoveCur( DPos(ln-1,0), false );
}

void GreenPadWnd::SetupSubMenu()
{
	if( HMENU m = getDocTypeSubMenu( hwnd() ) )
	{
		cfg_.SetDocTypeMenu( m, ID_CMD_DOCTYPE );
		::DrawMenuBar( hwnd() );
	}
}

void GreenPadWnd::GetTitleText( TCHAR *name )
{
	TCHAR *end = name;
	RzsString untitled(IDS_UNTITLED);
	const TCHAR* untitledText = untitled.c_str();
	RzsString appName(IDS_APPNAME);
	const TCHAR* appNameText = appName.c_str();
	if( elevated_ )
		end = my_lstrkpy( end, TEXT("(A)") );
	*end++ = TEXT('[');
	if( isUntitled() )
		end = my_lstrkpy( end, untitledText );
	else
		end = my_lstrkpy( end, filename_.name() );
	if( edit_.getDoc().isModified() )
		end = my_lstrkpy( end, TEXT(" *") );
	end = my_lstrkpy( end, TEXT("] - ") );
	end = my_lstrkpy( end, appNameText );
}

void GreenPadWnd::UpdateWindowName()
{
	// Adjusting the text displayed in the title bar
	// [FileName *] - GreenPad
	{
		TCHAR name[3+1+MAX_PATH+6+32+1]; // 3 = "(A)" elevated marker
		GetTitleText( name );
		SetText( name );
	}

	// Try to show CP number in the StBar
	static TCHAR cpname[32];
	TCHAR tmp[INT_DIGITS+1];
	if( (UINT)csi_==0xffffffff )
	{	// Unknow cs
		stb_.SetCsText( TEXT("UNKN") );
	}
	else if((UINT)csi_ >= 0xf0f00000 && (UINT)csi_ < 0xf1000000)
	{	// cs number is specified
		cpname[0] = TEXT('C'); cpname[1] = TEXT('P');
		my_lstrkpy( cpname+2, Int2lStr(tmp, csi_ & 0xfffff) );
		stb_.SetCsText( cpname );
	}
	else if (0 <= csi_ && csi_ < (int)charSets_.size() )
	{	// Get cs name from charSets_ list
		TCHAR *end = my_lstrkpy(cpname, charSets_[csi_].shortName);
		*end++ = TEXT(' ');
		*end++ = TEXT('(');
		end = my_lstrkpy( end, Int2lStr(tmp, charSets_[csi_].ID) );
		*end++ = TEXT(')');
		*end = TEXT('\0');
		stb_.SetCsText( cpname );
	} else {
		// csi_ does not match any pattern.
		stb_.SetCsText( Int2lStr(cpname, csi_) );
	}
	stb_.SetLbText( lb_ );
	edit_.SetLineBreakType( lb_ );
}

void GreenPadWnd::SetupMRUMenu()
{
	int nmru=0;
	// File menu position of the "Recent Files" popup. NOTE: this is a raw
	// positional index into the File menu; keep it in sync with rsrc/gp_rsrc.rc
	// whenever items are added/removed above it (see commit 26b8259, which
	// shifted this from 13 to 12 by removing the F5/Refresh item).
	enum { MRU_SUBMENU_POS = 12 };
	HMENU mparent = ::GetSubMenu(::GetMenu(hwnd()),0);
	if( HMENU m = ::GetSubMenu(mparent, MRU_SUBMENU_POS) )
	{
		nmru = cfg_.SetUpMRUMenu( m, ID_CMD_MRU );
		::DrawMenuBar( hwnd() );
	}
	::EnableMenuItem(mparent, MRU_SUBMENU_POS, MF_BYPOSITION|(nmru?MF_ENABLED:MF_GRAYED));
}

void GreenPadWnd::on_mru( int no )
{
	Path fn = cfg_.GetMRU(no);
	if( fn.len() != 0 )
		Open( fn, AutoDetect );
}



//-------------------------------------------------------------------------
// Settings update process
//-------------------------------------------------------------------------
editwing::VConfig GreenPadWnd::CurrentVConfig() const
{
	editwing::VConfig vc = cfg_.vConfig();
	if( readonly_ )
		vc.color[BG] = cfg_.readOnlyBgColor();
	return vc;
}

void GreenPadWnd::ReloadConfig( bool noSetDocType )
{
	LOGGER("GreenPadWnd::ReloadConfig begin");
	// document type load, document type
	if( !noSetDocType )
	{
		int t = cfg_.SetDocType( filename_ );
		if( HMENU m = getDocTypeSubMenu( hwnd() ) )
			cfg_.CheckMenu( m, t );
	}
	LOGGER("GreenPadWnd::ReloadConfig DocTypeLoaded");

	// Update document type display in status bar
	stb_.SetDocTypeText( cfg_.GetDocTypeName().c_str() );

	// Undo count limit, limit undo
	edit_.getDoc().SetUndoLimit( cfg_.undoLimit() );

	wrap_   = cfg_.wrapType();
	showLN_ = cfg_.showLN(); //       wt,    smart wrap,      line number,    Font...
	showUL_ = cfg_.showUL();
	edit_.getView().SetWrapLNandFont( wrap_, cfg_.wrapSmart(), showLN_, CurrentVConfig(), cfg_.GetZoom() );
	edit_.getView().ShowUnderline( showUL_ );
	LOGGER("GreenPadWnd::ReloadConfig ViewConfigLoaded");

	// keyword file, keyword file
	Path kwd = cfg_.kwdFile();
	FileR fp;
	if( kwd.len()!=0 && kwd.isFile() && fp.Open(kwd.c_str()) )
		edit_.getDoc().SetKeyword(reinterpret_cast<const unicode*>(fp.base()),fp.size()/sizeof(unicode));
	else
		edit_.getDoc().SetKeyword(NULL,0);
	LOGGER("GreenPadWnd::ReloadConfig KeywordLoaded, end");
}



//-------------------------------------------------------------------------
// Opening process
//-------------------------------------------------------------------------

bool GreenPadWnd::ShowOpenDlg( Path* fn, int* cs )
{
	// [Open][Cancel] Display the file name specification dialog to open
	RzsString txtfiles(IDS_TXTFILES);
	RzsString allfiles(IDS_ALLFILES);
	const TCHAR *flst[] = {
		txtfiles.c_str(),
		cfg_.txtFileFilter().c_str(),
		allfiles.c_str(),
		TEXT("*.*")
	};
	aarr<TCHAR> filt = OpenFileDlg::ConnectWithNull(flst, countof(flst));

	OpenFileDlg ofd( charSets_ );
	bool ok = ofd.DoModal( hwnd(), filt.get(), filename_.c_str() );
	if( ok )
	{
		LOGGER( "GreenPadWnd::ShowOpenDlg ok" );
		*fn = ofd.filename();
		*cs = resolveCSI( ofd.csi() );
	}

	LOGGERF( TEXT("GreenPadWnd::ShowOpenDlg end, asked cs = %d"), (int)*cs );
	return ok;
}

bool GreenPadWnd::Open( const ki::Path& fn, int cs, bool always )
{
	if( isUntitled() && !edit_.getDoc().isModified() )
	{
		// If it is untitled and unchanged, open it yourself.
		return OpenByMyself( fn, cs, true, always );
	}
	else
	{
		// If the mode is to open in the same window, do that.
		if( cfg_.openSame() )
			return ( AskToSave() ? OpenByMyself( fn, cs, true, true ) : true );

		// If not, pass it on to something else
		String
			cmd  = TEXT("-c");
			cmd += SInt2Str( cs ).c_str();
			cmd += TEXT(" \"");
			cmd += fn;
			cmd += TEXT('\"');
		BootNewProcess( cmd.c_str() );
		return true;
	}
}
BOOL CALLBACK GreenPadWnd::PostMsgToFriendsProc(HWND hwnd, LPARAM lPmsg)
{
	TCHAR classn[256];
	if(::IsWindow(hwnd))
	{
		if( ::GetClassName(hwnd, classn, countof(classn))
		&&  !my_lstrcmp(classn, className_) )
			::PostMessage(hwnd, (UINT)lPmsg, 0, 0);
	}
	return TRUE; // Next hwnd
}
BOOL GreenPadWnd::PostMsgToAllFriends(UINT msg)
{
	return EnumWindows(PostMsgToFriendsProc, static_cast<LPARAM>(msg));
}
bool GreenPadWnd::OpenByMyself( const ki::Path& fn, int cs, bool needReConf, bool always )
{
	LOGGERS( fn.c_str() );
	// If you can't open the file, that's it.
	TextFileR tf(cs);

	if( !tf.Open( fn.c_str(), always ) )
	{
		// ERROR!
		int err = GetLastError();
		RzsString ids_oerr(IDS_OPENERROR);
		String fnerror = fn; fnerror+= TEXT('\n'); fnerror += ids_oerr.c_str();
		fnerror += SInt2Str(err).c_str();
		if( err == ERROR_ACCESS_DENIED )
		{
			if ( fn.isDirectory() )
			{ // We cannot open dir yet
				fnerror += RzsString(IDS_CANTOPENDIR).c_str(); // Can not open directory!
				MsgBox( fnerror.c_str(), ids_oerr.c_str(), MB_OK );
				return false;
			}
			// cannot open file for READ.
			// Directly try to open elevated.
			//fnerror += TEXT(": Access Denied\n\nTry to open elevated?");
			//if (IDYES == MsgBox( fnerror.c_str(), RzsString(IDS_OPENERROR).c_str(), MB_YESNO ))
			on_openelevated(fn);
			return false;
		}
		MsgBox( fnerror.c_str(), ids_oerr.c_str() );
		return false; // Failed to open.
	}
	else
	{
		// Check for Write access and Prompt the user
		// if he would like to elevate so the file can be written.
		// Detect netwrk path \\... \\?\UNC
		int drivestart=0;
		bool networkpath = false;
		if( fn[0] == TEXT('\\') && fn[1] == TEXT('\\') )
		{
			if( fn[2] != '?' && fn[2] != '.' ) // \\server style
			{
				networkpath = true;
			}
			else if( fn[3] == '\\' ) // \\?\ style
			{
				if( fn[4] && fn[5] == ':') // \\?\X:
				{
					drivestart = 4;
					networkpath = false;
				}
				else if(
				    fn[7] == '\\'  // \\?\UNC\server style
				&& (fn[4] == 'U' || fn[4] == 'u')
				&& (fn[5] == 'N' || fn[5] == 'n')
				&& (fn[6] == 'C' || fn[6] == 'c') )
				{
					networkpath = true;
				}
			}
		}
		// Do not try to open the file for reading if it is a network
		// path, a netword drive or a CDROM.
		bool notry = networkpath;
		if (!notry)
		{ // Not a network path check if it is a network drive or cd
			TCHAR drive[4];
			drive[0] = fn[drivestart+0];
			drive[1] = fn[drivestart+1];
			drive[2] = fn[drivestart+2];
			drive[3] = TEXT('\0');
			UINT DT = GetDriveType(drive);
			notry = (DT == DRIVE_REMOTE) || (DT == DRIVE_CDROM);
		}

		// Never use TextFileW here: it empties the file.
		FileW fw;
		if (!notry && !fw.Open( fn.c_str(), /*creat=*/false ) && GetLastError() == ERROR_ACCESS_DENIED )
		{
			if( !networkpath )
			{
				String fnerror = fn; fnerror += RzsString(IDS_NOWRITEACESS).c_str();
				if ( IDYES == MsgBox( fnerror.c_str(), RzsString(IDS_OPENERROR).c_str(), MB_YESNO ) )
				{
					on_openelevated(fn);
					return false;
				}
			}
		}
	}


	// Update internal management information
	if( fn[0]==TEXT('\\') || (fn[0] && fn[1]==TEXT(':')) )
		// Absolute path: '\file', 'x:\file', '\\share\file', '\\?\...', 'c:\\file' etc.
		filename_ = fn;
	else
		filename_ = Path( Path::Cur ) + fn;
	if( tf.size() )
	{
		csi_      = charSets_.findCsi( tf.codepage() );
		if( (UINT)csi_ == 0xffffffff )
			csi_       = 0xf0f00000 | tf.codepage();

		if( tf.nolb_found() )
			lb_       = cfg_.GetNewfileLB();
		else
			lb_       = tf.linebreak();
	}
	else
	{ // If it is an empty file, it is treated the same as creating a new file.
	  // If the file is empty, it is treated as if it were newly created.
		csi_      = cfg_.GetNewfileCsi();
		lb_       = cfg_.GetNewfileLB();
	}
	filename_.BeShortLongStyle();

	// Set the current directory to a location other than the file location
	// (If you do not do this, you will not be able to delete the directory with open files.)
	// Make sure the current directory is somewhere other than where the file is located.
	// (otherwise the directory with the open file cannot be deleted)
	::SetCurrentDirectory( Path(filename_).BeDriveOnly().c_str() );

	// Update display depending on document type
	// Update display according to document type
	if( needReConf )
		ReloadConfig();

	// open
	edit_.getDoc().ClearAll();
	stb_.SetText( RzsString(IDS_LOADING).c_str() );
	old_filetime_ = filename_.getLastWriteTime(); // Save timestamp
	//::EnableWindow(edit_.hwnd(), FALSE);
	edit_.getDoc().OpenFile( tf );
	//::EnableWindow(edit_.hwnd(), TRUE);
	stb_.SetText( TEXT("1,1") );
	{
		// Show U+XXXX for the character at initial cursor position (line 0, col 0)
		const unicode* line0 = edit_.getDoc().tl(0);
		if( line0 )
			stb_.SetUnicode( line0 );
	}

	// Title bar update
	UpdateWindowName();

	// Add to [Recent Files]
	if( cfg_.AddMRU( filename_ ) )
		PostMsgToAllFriends(GPM_MRUCHANGED);

	return true;
}



//-------------------------------------------------------------------------
// Preservation treatment
//-------------------------------------------------------------------------

bool GreenPadWnd::ShowSaveDlg()
{
	// [Save][Cancel] Display the save destination file name specification dialog
	RzsString allfiles(IDS_ALLFILES);
	const TCHAR *flst[] = {
		allfiles.c_str(),
		TEXT("*.*")
	};
	aarr<TCHAR> filt = SaveFileDlg::ConnectWithNull( flst, countof(flst) );

	SaveFileDlg sfd( charSets_, csi_, lb_ );
	StatusBar::SaveRestoreText SaveRest(stb_);
	stb_.SetText( TEXT("Saving file...") );
	if( !sfd.DoModal( hwnd(), filt.get(), filename_.c_str() ) )
		return false;

	const int csi = sfd.csi();
	bool invalidCS = false;
	if( (UINT)csi == 0xffffffff )
		invalidCS = true;
	else if( (UINT)csi >= 0xf0f00000 && (UINT)csi < 0xf1000000 )
	{
		int neededcs = TextFileR::neededCodepage( resolveCSI(csi) );
		// neededcs i 0 in case it is internaly handled.
		invalidCS = neededcs != 0 && !::IsValidCodePage( neededcs );
	}
	if( invalidCS )
	{
		MsgBox( RzsString(IDS_INVALIDCP).c_str(), NULL, MB_OK);
		return false; // Fail if selected codepage is invalid.
	}

	filename_ = sfd.filename();
	csi_      = sfd.csi();
	lb_       = sfd.lb();

	return true;
}

bool GreenPadWnd::Save_showDlgIfNeeded()
{
	bool wasUntitled = isUntitled();

	// [Save][Cancel] Display dialog if file name is undecided
	if( isUntitled() )
		if( !ShowSaveDlg() )
			return false;
	if( Save() )
	{
		if( wasUntitled )
			ReloadConfig(); // Update display depending on document type
		return true;
	}
	return false;
}

bool GreenPadWnd::AskToSave()
{
	// If it has been changed,
	// [Yes][No][Cancel] Ask whether to save.
	// If you want to save
	// [Save][Cancel] Display dialog if file name is undecided

	if( edit_.getDoc().isModified() )
	{
		int answer = MsgBox(
			RzsString(IDS_ASKTOSAVE).c_str(),
			RzsString(IDS_APPNAME).c_str(),
			MB_YESNOCANCEL|MB_ICONQUESTION
		);
		if( answer == IDYES )    return Save_showDlgIfNeeded();
		if( answer == IDCANCEL ) return false;
	}
	return true;
}

void GreenPadWnd::ShowSaveFailure( UINT msgId, DWORD err, const TCHAR* copy )
{
	edit_.getDoc().SetModifyFlag();

	String msg = filename_ + TEXT("\n\n");
	msg += RzsString(msgId).c_str();
	if( copy )
		msg += TEXT("\n"), msg += copy;
	msg += TEXT("\n\nError #");
	msg += SInt2Str(err).c_str();
	TCHAR sys[256];
	if( ::FormatMessage( FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,
			NULL, err, 0, sys, countof(sys), NULL ) )
		msg += TEXT(": "), msg += sys;
	MsgBox( msg.c_str(), RzsString(IDS_SAVEERROR).c_str(), MB_OK|MB_ICONERROR );
}

bool GreenPadWnd::Save()
{
	int save_Csi;

	if((UINT)csi_ == 0xffffffff)
		save_Csi = ::GetACP();
	else
		save_Csi = resolveCSI(csi_);

	if (!save_Csi) save_Csi = ::GetACP(); // in case

	// First choice: write a temporary file and swap it with the original,
	// so that a failure never damages the original.
	TCHAR tmp[MAX_PATH];
	bool saved = false, tmpComplete = false;
	if( CreateTempForReplace( filename_.c_str(), tmp ) )
	{
		TextFileW tf( save_Csi, lb_ );
		if( tf.Open( tmp ) )
		{
			if( !edit_.getDoc().SaveFile( tf ) )
			{
				DWORD err = GetLastError();
				::DeleteFile( tmp );
				ShowSaveFailure( IDS_SAVEFAILED_KEPT, err, NULL );
				return false;
			}
			tmpComplete = true;
			saved = ReplaceByTemp( filename_.c_str(), tmp );
		}
		if( !tmpComplete )
			::DeleteFile( tmp );
	}

	if( !saved )
	{	// Overwrite in place
		TextFileW tf( save_Csi, lb_ );

		if( !tf.Open( filename_.c_str() ) )
		{
			// Error!
			DWORD err = GetLastError();
			if( tmpComplete )
				::DeleteFile( tmp );
			String fnerror = filename_ + TEXT("\n\nError #");
			fnerror += SInt2Str(err).c_str();
			MsgBox( fnerror.c_str(), RzsString(IDS_SAVEERROR).c_str() );
			return false;
		}
		if( !edit_.getDoc().SaveFile( tf ) )
		{
			// The file is already damaged, but the text is still here.
			DWORD err = GetLastError();
			// Do not offer to reload the damaged file.
			old_filetime_ = filename_.getLastWriteTime();
			if( tmpComplete ) // Leave the complete copy to the user.
				ShowSaveFailure( IDS_SAVEFAILED_COPY, err, tmp );
			else
				ShowSaveFailure( IDS_SAVEINCOMPLETE, err, NULL );
			return false;
		}
		if( tmpComplete )
			::DeleteFile( tmp );
	}
	edit_.getDoc().ClearModifyFlag();
	UpdateWindowName();
	// [Recently used files] Update
	if( cfg_.AddMRU( filename_ ) )
		PostMsgToAllFriends(GPM_MRUCHANGED);

	old_filetime_ = filename_.getLastWriteTime(); // Save timestamp
	return true;
}



//-------------------------------------------------------------------------
// Initializing the main window
//-------------------------------------------------------------------------

GreenPadWnd::ClsName GreenPadWnd::className_ = TEXT("GreenPad MainWnd");

GreenPadWnd::GreenPadWnd()
	#ifndef FORCE_RTL_LAYOUT
	: WndImpl  ( className_, WS_OVERLAPPEDWINDOW, WS_EX_ACCEPTFILES)
	#else
	: WndImpl  ( className_, WS_OVERLAPPEDWINDOW, WS_EX_ACCEPTFILES|WS_EX_LAYOUTRTL )
	#endif
	, search_  ( *this, edit_ )
	, charSets_( cfg_.GetCharSetList() )
	, keyMod_  ( 0 )
	, keyVk_   ( 0 )
	, keyIgnore_( 0 )
	, keymapLoaded_( false )
	, old_cur_ ( DPos(0,0) )
	, old_sel_ ( DPos(0,0) )
	, csi_     ( cfg_.GetNewfileCsi() )
	, lb_      ( cfg_.GetNewfileLB() )
	, wrap_    ( -1 )
	, readonly_( false )
	, elevated_( isProcessElevated() )
{
	LOGGER( "GreenPadWnd::Construct begin" );

	// Keep resource selection aligned with the current UI language.
	// This stabilizes menu language lookup when multiple localized
	// resources are embedded in the same executable.
	LANGID uiLang = ::GetUserDefaultUILanguage();
	::SetThreadLocale( MAKELCID(uiLang, SORT_DEFAULT) );

	static WNDCLASS wc;
	wc.style         = 0; //CS_HREDRAW|CS_VREDRAW;
	wc.hIcon         = app().LoadIcon( IDR_MAIN );
	wc.hCursor       = app().LoadOemCursor( IDC_ARROW );
	wc.lpszMenuName  = NULL;
	wc.lpszClassName = className_;
	WndImpl::Register( &wc );
#ifndef NO_IME
	ime().EnableGlobalIME( true );
#endif
	LOGGER( "GreenPadWnd::Construct end" );
}

void GreenPadWnd::on_create( CREATESTRUCT* cs )
{
	LOGGER("GreenPadWnd::on_create begin");

	LoadKeyMap();
	HMENU hMenu = LoadLocalizedMainMenu(app().hinst());
	if (hMenu)
		keymap_.ApplyToMenu(hMenu);
	if (hMenu)
		::SetMenu(hwnd(), hMenu);

	edit_.Create( NULL, hwnd(), 0, 0, 100, 100 );
	LOGGER("GreenPadWnd::on_create edit created");
	edit_.SendMsg( EM_SETREADONLY, readonly_ ? TRUE : FALSE, 0 );
	edit_.getDoc().AddHandler( this );
	edit_.getCursor().AddHandler( this );
	// Create status bar
	stb_.SetParent(hwnd()); // Only if it must be shown
	stb_.SetStatusBarVisible( cfg_.showStatusBar() );
	stb_.SetReadOnly( readonly_ );

	LOGGER("GreenPadWnd::on_create halfway");

	search_.LoadFromINI();
	SetupSubMenu();
	SetupMRUMenu();

	LOGGER("GreenPadWnd::on_create menu");
}

void GreenPadWnd::SetReadOnly( bool ro )
{
	readonly_ = ro;
	search_.SetReadOnly( ro );
	if( stb_.hwnd() )
		stb_.SetReadOnly( ro );
	if( edit_.hwnd() )
	{
		edit_.SendMsg( EM_SETREADONLY, ro ? TRUE : FALSE, 0 );
		edit_.getView().SetFont( CurrentVConfig(), cfg_.GetZoom() );
	}
}

void GreenPadWnd::LayoutEditArea( int width, int height )
{
	int w = width;
	int h = height;
	if( w < 0 ) w = 0;
	if( h < 0 ) h = 0;
	edit_.MoveTo( 0, 0, w, h );
}

bool GreenPadWnd::StartUp( const Path& fn, int cs, int ln )
{
	LOGGER( "GreenPadWnd::StartUp begin" );
	Create( 0, 0, cfg_.GetWndX(), cfg_.GetWndY(), cfg_.GetWndW(), cfg_.GetWndH(), 0 );
	LOGGER( "GreenPadWnd::Created" );
	if( fn.len()==0 || !OpenByMyself( fn, cs ) )
	{
		LOGGER( "for new file..." );

		// If the file is not opened
		ReloadConfig( fn.len()==0 );
		LOGGER( "GreenPadWnd::StartUp reloadconfig end" );
		UpdateWindowName();
		stb_.SetText( TEXT("1,1") );
		{
			const unicode* line0 = edit_.getDoc().tl(0);
			if( line0 )
				stb_.SetUnicode( line0 );
		}
		LOGGER( "GreenPadWnd::StartUp updatewindowname end" );
	}
	stb_.SetZoom( cfg_.GetZoom() );

	// Jump to specified line
	if( ln != -1 )
		JumpToLine( ln );

	ShowUp2();
	LOGGER( "showup!" );

	// Refresh status bar after ShowWindow triggers WM_SIZE/AutoResize
	// (AutoResize resets part text; UpdateWindowName restores CS/LB fields)
	UpdateWindowName();
	ShowKeyMapErrors();

	LOGGER( "GreenPadWnd::StartUp end" );
	return true;
}

void GreenPadWnd::ShowUp2()
{
	Window::ShowUp( cfg_.GetWndM() ? SW_MAXIMIZE : SW_SHOW );
	Window::SetFront();
}


//-------------------------------------------------------------------------
// startup routine
//	Parse the command line
//-------------------------------------------------------------------------

int kmain()
{
	// MsgBox(GetCommandLine(), TEXT("Command Line"), MB_OK);
	LOGGER( "kmain() begin" );

	// Load runtime language file from lang/ directory next to the exe.
	// Language priority: command-line (-exx-XX) > ini (Language=xx_XX) > OS auto-detect
	{
		wchar_t exePath[MAX_PATH];
		GetModuleFileNameW(nullptr, exePath, MAX_PATH);
		wchar_t* lastSlash = wcsrchr(exePath, L'\\');
		if (lastSlash) *lastSlash = L'\0';

		wchar_t langDir[MAX_PATH + 8]; // + "\\lang"
		wsprintfW(langDir, L"%s\\lang", exePath);

		// 1. Check command-line: GreenPad.exe -eja-JP (or -eja_JP) ...
		wchar_t langFromCmdLine[32] = L"";
		{
			int argc = 0;
			LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
			if (argv) {
				for (int i = 1; i < argc; ++i) {
					if (argv[i][0] == L'-' && argv[i][1] == L'e' && argv[i][2] != L'\0') {
						lstrcpynW(langFromCmdLine, argv[i] + 2, 32);
						break;
					}
				}
				LocalFree(argv);
			}
		}

		// 2. Check ini file: Language=ja-JP (or ja_JP)
		// ConfigManager uses either the current username or "SharedConfig" as section.
		wchar_t langFromIni[32] = L"";
		{
			wchar_t iniPath[MAX_PATH];
			DWORD len = GetModuleFileNameW(nullptr, iniPath, MAX_PATH);
			if (len > 3)
				lstrcpyW(iniPath + len - 3, L"ini");
			// Try username section first
			wchar_t username[256] = L"";
			DWORD unLen = 256;
			GetUserNameW(username, &unLen);
			if (username[0])
				GetPrivateProfileStringW(username, L"Language", L"", langFromIni, 32, iniPath);
			// Fall back to SharedConfig section
			if (!langFromIni[0])
				GetPrivateProfileStringW(L"SharedConfig", L"Language", L"", langFromIni, 32, iniPath);
		}

		// Apply priority: cmdline > ini > auto-detect
		const wchar_t* locale =
			langFromCmdLine[0] ? langFromCmdLine :
			langFromIni[0]     ? langFromIni     :
			nullptr;

		LangManager::AutoLoad(langDir, locale);
	}

	GreenPadWnd wnd;
	{
		Argv  arg;
		ulong   i;
		int optL = -1;
		int optC = 0;

		LOGGER( "argv processed" );

	  //-- Process option switches first

		for( i=1; i<arg.size() && arg[i][0]==TEXT('-'); ++i )
			switch( arg[i][1] )
			{
			case TEXT('c'):
				optC = String::GetInt( arg[i]+2 );
				break;
			case TEXT('e'):
				// locale; already handled by language block above
				break;
			case TEXT('l'):
				optL = String::GetInt( arg[i]+2 );
				break;
			case TEXT('r'):
				wnd.SetReadOnly(true);
				break;
			}

		LOGGER( "option processed" );

	  //-- then filename
		Path file;
		if( i < arg.size() )
		{
			file = arg[i];
			if( !file.isFile() )
			{
				ulong j; // Even if you are half-skilled without "", you can deal with it as well.
				for( j=i+1; j<arg.size(); ++j )
				{
					file += ' ';
					file += arg[j];
					if( file.isFile() )
						break;
				}

				if( j==arg.size() )
					file = arg[i];
				else
					i=j;
			}
		}

		LOGGER( "filename processed" );

	  //-- If there are any remaining arguments, start a new process with them

		if( ++i < arg.size() )
		{
			String cmd;
			for( ; i<arg.size(); ++i )
			{
				cmd += TEXT('\"');
				cmd += arg[i];
				cmd += TEXT("\" ");
			}
			::BootNewProcess( cmd.c_str() );
		}

		LOGGER( "newprocess booted" );

	  //-- Main window launch
		if( !wnd.StartUp(file, optC, optL) )
			return -1;

		TS.reset();
	}

  //-- Main loop

	LOGGER( "kmain() startup ok" );

	wnd.MsgLoop();

	LOGGER( "fin" );
	return 0;
}
