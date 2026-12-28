
#include "kilib/stdafx.h"
#include "kilib/find.h"
#include "ConfigManager.h"
#include "rsrc/resource.h"
#include "RSearch.h"
#include "LangManager.h"
using namespace ki;
using namespace editwing;



void BootNewProcess( const TCHAR* cmd ); // in GpMain.cpp

//-------------------------------------------------------------------------
// Setting item management.
// When switched with SetDocType, document type dependent items are automatically changed.
// Swapping and stuff.
//-------------------------------------------------------------------------

ConfigManager::ConfigManager()
{
	// Initialize built-in default font (may be overridden by ini below)
	my_lstrcpys( defaultFontName_, countof(defaultFontName_), TEXT("FixedSys") );
	defaultFontSize_   = 12;
	defaultFontWeight_ = FW_DONTCARE;
	defaultFontFlags_  = 0;
	defaultFontCS_     = DEFAULT_CHARSET;

	// Initialize EOL symbols to default (overridden by ini in LoadIni)
	eolSym_[0] = eolSym_[1] = eolSym_[2] = L'\x2193'; // ↓

	// Read the default layout settings before anything else.
	DocType d;
	d.name    = RzsString(IDS_DEFAULT).c_str();
	d.layfile = TEXT("default.lay");
	d.loaded  = false; // set unloaded flag.
	LoadLayout( &d );
	dtList_.Add( d );
	curDt_ = dtList_.begin();

	// ini loading
	LoadIni();
	SetDocTypeByName( newfileDoctype_ );
	LOGGER( "ConfigManager() initialized" );
}

ConfigManager::~ConfigManager()
{
	// ini save
	SaveIni();
}

bool ConfigManager::SetDocTypeByName( const ki::String& nam )
{
	// MessageBox(NULL, curDt_->name.c_str(), nam.c_str(), 0);
	if( curDt_->name == nam && curDt_->loaded )
		return 0; // Nothing to do.
	curDt_             = dtList_.begin();
	DtList::iterator b = dtList_.begin();
	DtList::iterator e = dtList_.end();
	for( ; b!=e; ++b )
		if( b->name == nam )
		{
			curDt_ = b;
			break;
		}
	LoadLayout( &*curDt_ );
	return 1;
}

int ConfigManager::SetDocType( const Path& fname )
{
	const unicode* uname = fname.ConvToWChar();

	int ct = 1;
	DtList::iterator i=dtList_.begin(), e=dtList_.end();
	if( fname.len() > 0 )
	{
		for( ++i; i!=e; ++i, ++ct )
			if( i->pattern.len() > 0 )
			{
				const unicode* upat = i->pattern.ConvToWChar();
				bool b = MatchDocType( uname, upat );
				i->pattern.FreeWCMem( upat );
				if( b ) break;
			}
		if( i == e )
			ct=0, i=dtList_.begin(); // If you can't find a suitable one, choose [Standard].
	}
	else
	{
		ct = 0;
	}

	SetDocTypeByName( i->name );

	fname.FreeWCMem( uname );
	return ct;
}

bool ConfigManager::MatchDocType
	( const unicode* fname, const unicode* pat )
{
	// Determine by matching pattern and fname...
	return reg_match( pat, fname, false );
}





//-------------------------------------------------------------------------
// Helpers for reading/writing *.lay files
//-------------------------------------------------------------------------

namespace {
	static inline int GetInt( const unicode* str )
		{ return String::GetInt( str ); }
	static inline ulong GetColor( const unicode* str )
		{ ulong v = Hex2Ulong( str ); return ((v&0x0000FF)<<16) | ((v&0x00FF00)<<0) | ((v&0xFF0000)>>16); }
}
// Brightness approximation, that does not take gamma into account.
#define COLBRIGHTNESS(x) ( (218*GetRValue(x) + 732*GetGValue(x) + 74*GetBValue(x))>>10 )

namespace {
	static COLORREF DefaultReadOnlyBgColor()
	{
		return RGB(255,240,240);
	}
}

//-------------------------------------------------------------------------
// LayData
//-------------------------------------------------------------------------

void LayData::SetDefaults()
{
	COLORREF bgcol  = ::GetSysColor(COLOR_WINDOW);
	bool     bright = COLBRIGHTNESS(bgcol) > 128;

	colors[0] = ::GetSysColor(COLOR_WINDOWTEXT);                        // TXT
	colors[1] = bright ? RGB(  0,  0,128) : RGB(128,255,255);           // KWD
	colors[2] = bgcol;                                                   // BG
	colors[3] = DefaultReadOnlyBgColor();                                // RO
	colors[4] = bright ? RGB(  0,128,  0) : RGB(255,255,128);           // CMT
	colors[5] = bright ? RGB(192,160,192) : RGB( 80, 64, 80);           // CTL
	colors[6] = ::GetSysColor(COLOR_WINDOWTEXT);                        // LN

	fontName[0]  = TEXT('\0');
	fontSize     = 0;
	fontWeight   = FW_DONTCARE;
	fontFlags    = 0;
	fontCS       = DEFAULT_CHARSET;
	fontQual     = DEFAULT_QUALITY;
	fontXWidth   = 0;

	tabSize      = 4;
	scBits       = 0x07; // EOF+EOL+TAB visible; HSP and ZSP (full-width space) not shown
	wrapType     = -1;
	wrapWidth    = 80;
	wrapSmart    = true;
	showLN       = true;
	showUL       = false;
}

//-------------------------------------------------------------------------
// ParseLayBuf — common .lay file parser
//
// Overlays the field values found in buf onto out.
// Fields absent from buf are left unchanged (caller pre-initialises out).
// Font bleed-prevention: if ft=+sz= are present but fw=/ff= are absent,
// fontWeight/fontFlags are reset to FW_DONTCARE/0 respectively.
// cl= fallback: if cl= is absent, colors[6] (LN) is set to colors[0] (TXT).
//-------------------------------------------------------------------------

void ConfigManager::ParseLayBuf(unicode* buf, size_t len, LayData& out)
{
	TCHAR readFontName[LF_FACESIZE] = {};
	int   readFontSize   = 0;
	LONG  readFontWeight = FW_DONTCARE;
	BYTE  readFontFlags  = 0;
	bool  fwFound = false, ffFound = false;
	bool  clfound = false;

	unicode* nptr = buf;
	for( unicode* ptr = buf; ptr < buf + len; ptr = nptr )
	{
		while( *nptr != L'\0' && *nptr != L'\r' && *nptr != L'\n' && *nptr != L'|' )
			nptr++;
		if( nptr < buf + len ) { *nptr++ = L'\0'; nptr += (*nptr == L'\n'); }
		if( nptr - ptr < 3 || ptr[0] == L';' || ptr[2] != L'=' ) continue;

		unicode key = (unicode)((ptr[0] << 8) | ptr[1]);
		ptr += 3;

		switch( key )
		{
		case 0x6374: out.colors[0] = GetColor(ptr); break; // ct: text
		case 0x636B: out.colors[1] = GetColor(ptr); break; // ck: keyword
		case 0x6362: out.colors[2] = GetColor(ptr); break; // cb: background
		case 0x6372: out.colors[3] = GetColor(ptr); break; // cr: RO background
		case 0x6363: out.colors[4] = GetColor(ptr); break; // cc: comment
		case 0x636E: out.colors[5] = GetColor(ptr); break; // cn: control char
		case 0x636C:                                        // cl: line number
			clfound = true;
			out.colors[6] = GetColor(ptr);
			break;
		case 0x6674:                                        // ft: font name
			my_lstrcpysW( readFontName, LF_FACESIZE, ptr );
			break;
		case 0x737A: readFontSize   = GetInt(ptr);              break; // sz: font size
		case 0x6677: readFontWeight = GetInt(ptr); fwFound = true; break; // fw: font weight
		case 0x6666: readFontFlags  = (BYTE)GetInt(ptr); ffFound = true; break; // ff: font flags
		case 0x6373: out.fontCS     = GetInt(ptr); break; // cs: charset
		case 0x6671: out.fontQual   = GetInt(ptr); break; // fq: font quality
		case 0x6678: out.fontXWidth = GetInt(ptr); break; // fx: font x-width
		case 0x7462: out.tabSize    = GetInt(ptr); break; // tb: tab width
		case 0x7363:                                        // sc: special char bits
			if( ptr + 4 < buf + len )
				out.scBits = ((ptr[0]!=L'0')<<0) | ((ptr[1]!=L'0')<<1)
				           | ((ptr[2]!=L'0')<<2) | ((ptr[3]!=L'0')<<3)
				           | ((ptr[4]!=L'0')<<4);
			break;
		case 0x7770: out.wrapType  = GetInt(ptr);      break; // wp: wrap type
		case 0x7777: out.wrapWidth = GetInt(ptr);      break; // ww: wrap width
		case 0x7773: out.wrapSmart = (0!=GetInt(ptr)); break; // ws: wrap smart
		case 0x6C6E: out.showLN    = (0!=GetInt(ptr)); break; // ln: line number
		case 0x756C: out.showUL    = (0!=GetInt(ptr)); break; // ul: caret line underline
		}
	}

	// cl fallback
	if( !clfound ) out.colors[6] = out.colors[0];

	// Font resolution with bleed-prevention
	if( readFontName[0] != TEXT('\0') && readFontSize > 0 )
	{
		my_lstrcpys( out.fontName, LF_FACESIZE, readFontName );
		out.fontSize   = readFontSize;
		out.fontWeight = fwFound ? readFontWeight : FW_DONTCARE;
		out.fontFlags  = ffFound ? readFontFlags  : 0;
	}
	else
	{
		// No complete font spec: apply only explicitly-set weight/flags
		if( fwFound ) out.fontWeight = readFontWeight;
		if( ffFound ) out.fontFlags  = readFontFlags;
	}
}

//-------------------------------------------------------------------------
// WriteLayBuf — common .lay file writer
//
// Serialises d into out (UTF-16 LE, no BOM).
// Returns the number of unicode characters written.
// Caller must provide a buffer of at least 1024 unicode characters.
//-------------------------------------------------------------------------

size_t ConfigManager::WriteLayBuf(unicode* out, const LayData& d)
{
	unicode* p = out;
	p += wsprintf(p, L"ct=%02X%02X%02X\n", GetRValue(d.colors[0]),GetGValue(d.colors[0]),GetBValue(d.colors[0]));
	p += wsprintf(p, L"ck=%02X%02X%02X\n", GetRValue(d.colors[1]),GetGValue(d.colors[1]),GetBValue(d.colors[1]));
	p += wsprintf(p, L"cb=%02X%02X%02X\n", GetRValue(d.colors[2]),GetGValue(d.colors[2]),GetBValue(d.colors[2]));
	p += wsprintf(p, L"cr=%02X%02X%02X\n", GetRValue(d.colors[3]),GetGValue(d.colors[3]),GetBValue(d.colors[3]));
	p += wsprintf(p, L"cc=%02X%02X%02X\n", GetRValue(d.colors[4]),GetGValue(d.colors[4]),GetBValue(d.colors[4]));
	p += wsprintf(p, L"cn=%02X%02X%02X\n", GetRValue(d.colors[5]),GetGValue(d.colors[5]),GetBValue(d.colors[5]));
	p += wsprintf(p, L"cl=%02X%02X%02X\n", GetRValue(d.colors[6]),GetGValue(d.colors[6]),GetBValue(d.colors[6]));
	p += wsprintf(p, L"ft=%s\n",  d.fontName);
	p += wsprintf(p, L"sz=%d\n",  d.fontSize);
	if( d.fontWeight != FW_DONTCARE )
		p += wsprintf(p, L"fw=%ld\n", d.fontWeight);
	if( d.fontFlags != 0 )
		p += wsprintf(p, L"ff=%d\n",  (int)d.fontFlags);
	if( d.fontCS != DEFAULT_CHARSET )
		p += wsprintf(p, L"cs=%d\n",  (int)d.fontCS);
	if( d.fontQual != DEFAULT_QUALITY )
		p += wsprintf(p, L"fq=%d\n",  d.fontQual);
	if( d.fontXWidth != 0 )
		p += wsprintf(p, L"fx=%d\n",  d.fontXWidth);
	p += wsprintf(p, L"tb=%d\n",  d.tabSize);
	p += wsprintf(p, L"sc=%c%c%c%c%c\n",
		(d.scBits& 1)?L'1':L'0', (d.scBits& 2)?L'1':L'0', (d.scBits& 4)?L'1':L'0',
		(d.scBits& 8)?L'1':L'0', (d.scBits&16)?L'1':L'0');
	p += wsprintf(p, L"wp=%d\n",  d.wrapType);
	p += wsprintf(p, L"ww=%d\n",  d.wrapWidth);
	p += wsprintf(p, L"ws=%d\n",  d.wrapSmart ? 1 : 0);
	p += wsprintf(p, L"ln=%d\n",  d.showLN    ? 1 : 0);
	p += wsprintf(p, L"ul=%d\n",  d.showUL    ? 1 : 0);
	return (size_t)(p - out);
}

//-------------------------------------------------------------------------
// Layout file editor dialog
//-------------------------------------------------------------------------

struct LayEditDlg A_FINAL: public ki::DlgImpl
{
private:
	ki::String layFileName_;
	COLORREF   colors_[7]; // [0]=TXT [1]=KWD [2]=BG [3]=RO [4]=CMT [5]=CTL [6]=LN
	TCHAR      fontName_[LF_FACESIZE];
	int        fontSize_;
	LONG       fontWeight_;
	BYTE       fontFlags_;
	int        fontCS_;    // cs= charset
	int        fontQual_;  // fq= font quality
	int        fontXWidth_; // fx= font x-width
	int        tabSize_;
	int        scBits_;    // bit0=EOF bit1=EOL bit2=TAB bit3=HSP bit4=ZSP
	int        wrapType_;  // -1=none 0=right-edge 1=fixed-width
	int        wrapWidth_;
	bool       wrapSmart_; // true=word false=char
	bool       showLN_;
	bool       showUL_;

	static const UINT kColorIds_[7];

	void PickColor(int idx)
	{
		CHOOSECOLOR cc = {};
		static COLORREF custColors_[16] = {};
		cc.lStructSize  = sizeof(cc);
		cc.hwndOwner    = hwnd();
		cc.lpCustColors = custColors_;
		cc.rgbResult    = colors_[idx];
		cc.Flags        = CC_FULLOPEN | CC_RGBINIT;
		if(ChooseColor(&cc))
		{
			colors_[idx] = cc.rgbResult;
			::InvalidateRect(item(kColorIds_[idx]), NULL, TRUE);
		}
	}

	void DrawColorButton(DRAWITEMSTRUCT* dis)
	{
		int idx = -1;
		for(int i = 0; i < 7; ++i)
			if(kColorIds_[i] == dis->CtlID) { idx = i; break; }
		if(idx < 0) return;

		COLORREF col = colors_[idx];
		HBRUSH hbr = ::CreateSolidBrush(col);
		::FillRect(dis->hDC, &dis->rcItem, hbr);
		::DeleteObject(hbr);

		HPEN hpen = ::CreatePen(PS_SOLID, 1,
			(dis->itemState & ODS_FOCUS) ? RGB(0, 120, 215) : RGB(100, 100, 100));
		HGDIOBJ hold = ::SelectObject(dis->hDC, hpen);
		RECT rc = dis->rcItem;
		::MoveToEx(dis->hDC, rc.left,     rc.top,        NULL);
		::LineTo  (dis->hDC, rc.right - 1, rc.top);
		::LineTo  (dis->hDC, rc.right - 1, rc.bottom - 1);
		::LineTo  (dis->hDC, rc.left,      rc.bottom - 1);
		::LineTo  (dis->hDC, rc.left,      rc.top);
		::SelectObject(dis->hDC, hold);
		::DeleteObject(hpen);

		TCHAR txt[8];
		wsprintf(txt, TEXT("%02X%02X%02X"),
			GetRValue(col), GetGValue(col), GetBValue(col));
		::SetTextColor(dis->hDC, COLBRIGHTNESS(col) > 128 ? RGB(0,0,0) : RGB(255,255,255));
		::SetBkMode(dis->hDC, TRANSPARENT);
		::DrawText(dis->hDC, txt, 6, &dis->rcItem,
			DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	}

	void UpdateFontDisplay()
	{
		bool bold   = (fontWeight_ >= FW_BOLD);
		bool italic = (fontFlags_ & 1) != 0;
		const TCHAR* style = bold ? (italic ? TEXT("Bold Italic") : TEXT("Bold"))
		                          : (italic ? TEXT("Italic")      : TEXT("Regular"));
		TCHAR buf[LF_FACESIZE + 32];
		wsprintf(buf, TEXT("%s %s %d"), fontName_, style, fontSize_);
		SetItemText(IDC_LAY_FONTNAME, buf);
	}

	void UpdateWrapControls()
	{
		bool isNone  = (isItemChecked(IDC_LAY_WRAP_NONE)  != 0);
		bool isWidth = (isItemChecked(IDC_LAY_WRAP_WIDTH) != 0);
		::EnableWindow(item(IDC_LAY_WRAPWIDTH), isWidth);
		::EnableWindow(item(IDC_LAY_SMARTWRAP), !isNone);
		::EnableWindow(item(IDC_LAY_WRAP_CHAR), !isNone);
	}

	void DialogToLayData(LayData& ld) const
	{
		for( int i = 0; i < 7; i++ ) ld.colors[i] = colors_[i];
		my_lstrcpys( ld.fontName, LF_FACESIZE, fontName_ );
		ld.fontSize   = fontSize_;
		ld.fontWeight = fontWeight_;
		ld.fontFlags  = fontFlags_;
		ld.fontCS     = fontCS_;
		ld.fontQual   = fontQual_;
		ld.fontXWidth = fontXWidth_;
		ld.tabSize    = tabSize_;
		ld.scBits     = scBits_;
		ld.wrapType   = wrapType_;
		ld.wrapWidth  = wrapWidth_;
		ld.wrapSmart  = wrapSmart_;
		ld.showLN     = showLN_;
		ld.showUL     = showUL_;
	}

	void LayDataToDialog(const LayData& ld)
	{
		for( int i = 0; i < 7; i++ ) colors_[i] = ld.colors[i];
		my_lstrcpys( fontName_, LF_FACESIZE, ld.fontName );
		fontSize_   = ld.fontSize;
		fontWeight_ = ld.fontWeight;
		fontFlags_  = ld.fontFlags;
		fontCS_     = ld.fontCS;
		fontQual_   = ld.fontQual;
		fontXWidth_ = ld.fontXWidth;
		tabSize_    = ld.tabSize;
		scBits_     = ld.scBits;
		wrapType_   = ld.wrapType;
		wrapWidth_  = ld.wrapWidth;
		wrapSmart_  = ld.wrapSmart;
		showLN_     = ld.showLN;
		showUL_     = ld.showUL;
	}

	void ParseLayData(unicode* buf, size_t len)
	{
		// Initialise LayData from current dialog state, overlay with file values,
		// then copy back.  All parsing logic lives in ParseLayBuf.
		LayData ld;
		DialogToLayData(ld);
		ConfigManager::ParseLayBuf( buf, len, ld );
		LayDataToDialog(ld);
	}

	bool SaveToFile()
	{
		ki::Path full = (ki::Path(ki::Path::Exe) += TEXT("type\\"));
		full += layFileName_.c_str();

		LayData ld;
		DialogToLayData(ld);

		unicode buf[1024];
		size_t len = ConfigManager::WriteLayBuf( buf, ld );

		HANDLE h = ::CreateFile(full.c_str(), GENERIC_WRITE, 0, NULL,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		if(h == INVALID_HANDLE_VALUE) return false;

		DWORD written;
		static const unicode kBOM = 0xFEFF;
		::WriteFile(h, &kBOM, sizeof(unicode), &written, NULL);
		::WriteFile(h, buf, (DWORD)(len * sizeof(unicode)), &written, NULL);
		::CloseHandle(h);
		return true;
	}

public:
	LayEditDlg(const TCHAR* layfile, HWND parent, const ConfigManager& cfg)
		: DlgImpl(IDD_EDITLAYOUT)
		, layFileName_(layfile)
	{
		// Initialise from defaults, then override font fields from ConfigManager.
		LayData ld;
		ld.SetDefaults();
		my_lstrcpys(ld.fontName, LF_FACESIZE, cfg.defaultFontName_);
		ld.fontSize   = cfg.defaultFontSize_;
		ld.fontWeight = cfg.defaultFontWeight_;
		ld.fontFlags  = cfg.defaultFontFlags_;
		ld.fontCS     = cfg.defaultFontCS_;
		LayDataToDialog(ld);

		unicode dataBuf[512];
		size_t len = ConfigManager::GetLayData(layfile, dataBuf, countof(dataBuf));
		if(len) ParseLayData(dataBuf, len);

		GoModal(parent);
	}

private:
	void on_init() override
	{
		LangManager& lm = LangManager::Get();
		const wchar_t* titleFmt = lm.GetDlgText(IDD_EDITLAYOUT, L"TitleFormat");
		if( titleFmt )
		{
			TCHAR title[MAX_PATH + 64];
			LangManager::Format(title, countof(title), titleFmt, layFileName_.c_str());
			::SetWindowText(hwnd(), title);
		}

		UpdateFontDisplay();

		TCHAR tmp[16];
		SetItemText(IDC_LAY_TABSZ, Int2lStr(tmp, tabSize_));

		if(scBits_ & 1)  CheckItem(IDC_LAY_SHOWEOF);
		if(scBits_ & 2)  CheckItem(IDC_LAY_SHOWNL);
		if(scBits_ & 4)  CheckItem(IDC_LAY_SHOWTAB);
		if(scBits_ & 8)  CheckItem(IDC_LAY_SHOWSPACE);
		if(scBits_ & 16) CheckItem(IDC_LAY_SHOWCTRLC);

		if(wrapType_ == -1)     CheckItem(IDC_LAY_WRAP_NONE);
		else if(wrapType_ == 0) CheckItem(IDC_LAY_WRAP_RIGHT);
		else                    CheckItem(IDC_LAY_WRAP_WIDTH);

		SetItemText(IDC_LAY_WRAPWIDTH, Int2lStr(tmp, wrapWidth_));

		if(wrapSmart_) CheckItem(IDC_LAY_SMARTWRAP);
		else           CheckItem(IDC_LAY_WRAP_CHAR);

		if(showLN_) CheckItem(IDC_LAY_SHOWLN);
		if(showUL_) CheckItem(IDC_LAY_SHOWUL);

		UpdateWrapControls();

		// Apply named-control translations explicitly.
		// ApplyToDialog() runs before on_init() but may enumerate children in
		// reverse Z-order; that misaligns static.N keys.  Named controls use
		// numeric-ID keys and are unaffected by order - however, to be safe we
		// force-apply them here so the correct locale text is always shown.
		static const UINT kTranslateCtrl[] = {
			IDC_CHOOSEFONT,
			IDC_LAY_SHOWEOF, IDC_LAY_SHOWNL,   IDC_LAY_SHOWTAB,
			IDC_LAY_SHOWSPACE, IDC_LAY_SHOWCTRLC, IDC_LAY_SHOWLN, IDC_LAY_SHOWUL,
			IDC_LAY_WRAP_NONE, IDC_LAY_WRAP_RIGHT, IDC_LAY_WRAP_WIDTH,
			IDC_LAY_SMARTWRAP, IDC_LAY_WRAP_CHAR,
		};
		for(int i = 0; i < (int)(sizeof(kTranslateCtrl)/sizeof(kTranslateCtrl[0])); ++i)
		{
			const wchar_t* t = lm.GetDlgCtrlText(IDD_EDITLAYOUT, kTranslateCtrl[i]);
			if(t) SetItemText(kTranslateCtrl[i], t);
		}
	}

	bool on_ok() override
	{
		TCHAR buf[64];
		GetItemText(IDC_LAY_TABSZ, countof(buf), buf);
		tabSize_ = String::GetInt(buf);
		if(tabSize_ < 1)  tabSize_ = 1;
		if(tabSize_ > 64) tabSize_ = 64;

		scBits_ = 0;
		if(isItemChecked(IDC_LAY_SHOWEOF))   scBits_ |= 1;
		if(isItemChecked(IDC_LAY_SHOWNL))    scBits_ |= 2;
		if(isItemChecked(IDC_LAY_SHOWTAB))   scBits_ |= 4;
		if(isItemChecked(IDC_LAY_SHOWSPACE)) scBits_ |= 8;
		if(isItemChecked(IDC_LAY_SHOWCTRLC)) scBits_ |= 16;

		wrapType_ = isItemChecked(IDC_LAY_WRAP_NONE)  ? -1
		          : isItemChecked(IDC_LAY_WRAP_RIGHT) ?  0 : 1;

		GetItemText(IDC_LAY_WRAPWIDTH, countof(buf), buf);
		wrapWidth_ = String::GetInt(buf);
		if(wrapWidth_ < 1) wrapWidth_ = 1;

		wrapSmart_ = (isItemChecked(IDC_LAY_SMARTWRAP) != 0);
		showLN_    = (isItemChecked(IDC_LAY_SHOWLN)    != 0);
		showUL_    = (isItemChecked(IDC_LAY_SHOWUL)    != 0);

		if(!SaveToFile())
		{
			MsgBox(TEXT("Failed to save layout file."), NULL, MB_OK | MB_ICONERROR);
			return false;
		}
		return true;
	}

	bool on_command(UINT cmd, UINT id, HWND /*ctrl*/) override
	{
		if(cmd == BN_CLICKED)
		{
			for(int i = 0; i < 7; ++i)
				if(kColorIds_[i] == id) { PickColor(i); return true; }

			switch(id)
			{
			case IDC_CHOOSEFONT:
				{
					LOGFONT lf = {};
					my_lstrcpys(lf.lfFaceName, LF_FACESIZE, fontName_);
					HDC hdc = ::GetDC(hwnd());
					lf.lfHeight    = -MulDiv(fontSize_, ::GetDeviceCaps(hdc, LOGPIXELSY), 72);
					::ReleaseDC(hwnd(), hdc);
					lf.lfWeight    = fontWeight_;
					lf.lfItalic    = (fontFlags_ & 1) ? TRUE : FALSE;
					lf.lfUnderline = (fontFlags_ & 2) ? TRUE : FALSE;
					lf.lfStrikeOut = (fontFlags_ & 4) ? TRUE : FALSE;
					lf.lfCharSet   = DEFAULT_CHARSET;

					CHOOSEFONT cf = {};
					cf.lStructSize = sizeof(cf);
					cf.hwndOwner   = hwnd();
					cf.lpLogFont   = &lf;
					cf.Flags       = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT;

					if(ChooseFont(&cf))
					{
						my_lstrcpys(fontName_, LF_FACESIZE, lf.lfFaceName);
						if(cf.iPointSize > 0) fontSize_ = cf.iPointSize / 10;
						fontWeight_ = lf.lfWeight;
						fontFlags_  = (BYTE)(
							  (lf.lfItalic    ? 1 : 0)
							| (lf.lfUnderline ? 2 : 0)
							| (lf.lfStrikeOut ? 4 : 0));
						UpdateFontDisplay();
					}
				}
				return true;

			case IDC_LAY_WRAP_NONE:
			case IDC_LAY_WRAP_RIGHT:
			case IDC_LAY_WRAP_WIDTH:
				UpdateWrapControls();
				return true;
			}
		}
		return false;
	}

	bool on_message(UINT msg, WPARAM /*wp*/, LPARAM lp) override
	{
		if(msg == WM_DRAWITEM)
		{
			DrawColorButton(reinterpret_cast<DRAWITEMSTRUCT*>(lp));
			return true;
		}
		return false;
	}
};

const UINT LayEditDlg::kColorIds_[7] = {
	IDC_LAY_COLOR_TXT, IDC_LAY_COLOR_KWD, IDC_LAY_COLOR_BG,
	IDC_LAY_COLOR_RO,  IDC_LAY_COLOR_CMT, IDC_LAY_COLOR_CTL, IDC_LAY_COLOR_LN
};

//-------------------------------------------------------------------------
// Settings dialog related
//-------------------------------------------------------------------------

struct ConfigDlg A_FINAL: public ki::DlgImpl
{
private:
	typedef ConfigManager::DtList::iterator DTI;
	ulong curSel_;
	void SaveDt()
	{
		DTI p=myDtl_.begin(), e=myDtl_.end();
		for( ulong ct=0; p!=e && ct!=curSel_; ++ct,++p );
		if( p==e ) return;

		TCHAR buf[MAX_PATH];
		GetItemText(IDC_DT_PAT, countof(buf), buf);
		p->pattern = buf;

		getComboBoxText(IDC_PAT_KWD, buf);
		p->kwdfile = buf;

		getComboBoxText(IDC_PAT_LAY, buf);
		p->layfile = buf;
	}
	void SelDt(ulong i)
	{
		DTI p=myDtl_.begin(), e=myDtl_.end();
		for( ulong ct=0; p!=e && ct!=i; ++ct,++p );
		if( p==e ) return;

		curSel_ = i;
		SetItemText(IDC_DT_PAT, p->pattern.c_str());
		if( p->kwdfile.len()==0 )
			SendMsgToItem(IDC_PAT_KWD, CB_SETCURSEL);
		else
			SendMsgToItem(IDC_PAT_KWD,CB_SELECTSTRING,p->kwdfile.c_str());
		SendMsgToItem(IDC_PAT_LAY,CB_SELECTSTRING,p->layfile.c_str());
	}
	void on_deldoctype()
	{
		ulong ct;
		DTI p=myDtl_.begin(), e=myDtl_.end();
		for( ct=0; p!=e && ct!=curSel_; ++ct,++p );
		if( p==e ) return;

		String msg = TEXT("[");
		msg += p->name, msg += TEXT("]"), msg += RzsString(IDS_OKTODEL).c_str();
		if( IDNO ==
			MsgBox( msg.c_str(), RzsString(IDS_APPNAME).c_str(), MB_YESNO ) )
			return;

		myDtl_.Del(p);
		SendMsgToItem( IDC_DOCTYPELIST, LB_DELETESTRING, ct );
		SelDt(0);
		if( ct+1 == (ulong)SendMsgToItem(IDC_NEWDT,CB_GETCURSEL) )
			SendMsgToItem( IDC_NEWDT, CB_SETCURSEL );
		SendMsgToItem( IDC_NEWDT, CB_DELETESTRING, ct+1 );
	}
	void on_newdoctype()
	{
		struct NewDocTypeDlg A_FINAL: public DlgImpl
		{
			NewDocTypeDlg(HWND wnd)
				: DlgImpl(IDD_ADDDOCTYPE) { GoModal(wnd); }
			bool on_ok() override
			{
				TCHAR buf[MAX_PATH];
				GetItemText(IDC_NAME, countof(buf), buf);
				name = buf;
				GetItemText(IDC_EXT, countof(buf), buf);
				ext=buf;
				return true;
			}
			String name;
			String ext;
		} dlg( hwnd() );
		if( IDOK == dlg.endcode() )
		{
			ConfigManager::DocType ndt;
			TCHAR buf[MAX_PATH];
			getComboBoxText( IDC_PAT_KWD, buf );
			ndt.kwdfile = buf;

			getComboBoxText( IDC_PAT_LAY, buf );
			ndt.layfile = buf;

			ndt.name = dlg.name;
			ndt.pattern = TEXT(".*\\.")+dlg.ext+TEXT("$");
			myDtl_.Add(ndt);
			SendMsgToItem( IDC_DOCTYPELIST, LB_ADDSTRING, ndt.name.c_str() );
			SendMsgToItem( IDC_NEWDT, CB_ADDSTRING, ndt.name.c_str() );
		}
	}

public:
	ConfigDlg( ConfigManager& cfg, HWND wnd )
		: DlgImpl( IDD_CONFIG )
		, curSel_( 0xffffffff )
		, cfg_( cfg )
	{
		for( DTI i=++cfg_.dtList_.begin(); i!=cfg_.dtList_.end(); ++i )
			myDtl_.Add( *i );
		GoModal( wnd );
	}

private:
	void on_init() override
	{
		TCHAR tmp[INT_DIGITS+1];
		SetItemText( IDC_LATEST_NUM, Int2lStr(tmp, cfg_.mrus_) );
		if( cfg_.undoLimit() == -1 )
		{
			CheckItem(IDC_UNDOLIM1);
			SetItemText(IDC_UNDO_CT, TEXT("20") );
		}
		else
		{
			CheckItem(IDC_UNDOLIM2);
			SetItemText(IDC_UNDO_CT, Int2lStr(tmp, cfg_.undoLimit()) );
		}
		if( cfg_.countByUnicode() )
		{
			CheckItem(IDC_COUNTBYLETTER);
			UncheckItem(IDC_COUNTBYLETTER2);
		}
		else
		{
			UncheckItem(IDC_COUNTBYLETTER);
			CheckItem(IDC_COUNTBYLETTER2);
		}

		SetItemText(IDC_TXTFILT, cfg_.txtFileFilter().c_str() );
		SetItemText(IDC_EXTCMD, cfg_.extCmd().c_str() );

		if( cfg_.openSame() )
			CheckItem(IDC_OPENSAME);
		if( cfg_.rememberWindowSize_ )
			CheckItem(IDC_REMSIZE);
		if( cfg_.rememberWindowPlace_ )
			CheckItem(IDC_REMPLACE);

		CharSetList& csl = cfg_.GetCharSetList();
		for(ulong i=1; i<csl.size(); ++i)
			SendMsgToItem( IDC_NEWCS, CB_ADDSTRING, csl[i].longName );
		SendMsgToItem( IDC_NEWCS, CB_SETCURSEL, csl.findCsi(cfg_.newfileCharset_)-1 );
		SendMsgToItem( IDC_NEWLB, CB_ADDSTRING, TEXT("CR") );
		SendMsgToItem( IDC_NEWLB, CB_ADDSTRING, TEXT("LF") );
		SendMsgToItem( IDC_NEWLB, CB_ADDSTRING, TEXT("CRLF") );
		SendMsgToItem( IDC_NEWLB, CB_SETCURSEL, cfg_.newfileLB_ );

		ulong nfd_idx=0, nfd_cnt=1;
		SendMsgToItem( IDC_NEWDT, CB_ADDSTRING,
			cfg_.dtList_.begin()->name.c_str() );
		for( DTI i=myDtl_.begin(), e=myDtl_.end(); i!=e; ++i,++nfd_cnt )
		{
			SendMsgToItem( IDC_DOCTYPELIST, LB_ADDSTRING, i->name.c_str() );
			SendMsgToItem( IDC_NEWDT, CB_ADDSTRING, i->name.c_str() );
			if( i->name == cfg_.newfileDoctype_ )
				nfd_idx = nfd_cnt;
		}
		SendMsgToItem( IDC_DOCTYPELIST, LB_SETCURSEL, 0, 0 ); // Select 1st in list
		SendMsgToItem( IDC_NEWDT, CB_SETCURSEL, nfd_idx );

		FindFile f;
		WIN32_FIND_DATA fd;
		Path exepath(Path::Exe);
		exepath += TEXT("type\\*.kwd");
		f.Begin( exepath.c_str() );
		SendMsgToItem( IDC_PAT_KWD, CB_ADDSTRING, TEXT("") );
		while( f.Next(&fd) )
			SendMsgToItem( IDC_PAT_KWD, CB_ADDSTRING, fd.cFileName );

		// Add ini section [xxx.lay] to the the layout the droplist
		{
			IniFile ini;
			TCHAR buf[512];
			buf[0] = TEXT('\0');
			size_t sz = ::GetPrivateProfileString(TEXT("DocType"), NULL, TEXT(""), buf, countof(buf), ini.getName());
			for( TCHAR *p = buf; p<buf+sz && *p; )
			{
				//MessageBox(NULL, p, NULL, 0);
				size_t pplen = my_lstrlen(p);
				if( pplen > 4 && !my_lstrcmpiAscii(p+pplen - 4, TEXT(".lay") ) )
					SendMsgToItem( IDC_PAT_LAY, CB_ADDSTRING, p );

				p += pplen + 1; // Next...
			}
		}
		// Add all *.lay files to the layout the droplist
		exepath.TrimRight(3);
		exepath += TEXT("lay");
		f.Begin( exepath.c_str() );
		while( f.Next(&fd) )
			SendMsgToItem( IDC_PAT_LAY, CB_ADDSTRING, fd.cFileName );

		SelDt(0);

		SetCenter( hwnd(), ::GetParent(hwnd()) );
	}

	// Gets the string from the currently selected item
	// of the specified combobox idc and open it as a file
	// buf MUST of length MAX_PATH
	bool getComboBoxText( UINT idc, TCHAR buf[MAX_PATH] )
	{
		buf[0]=TEXT('\0');
		int idx = SendMsgToItem(idc, CB_GETCURSEL);
		int len = SendMsgToItem(idc, CB_GETLBTEXTLEN, idx);
		if( 0 < len && len < MAX_PATH )
		{
			return 0 < SendMsgToItem( idc, CB_GETLBTEXT, idx, reinterpret_cast<LPARAM>(buf) );
		}
		return false;
	}
	void on_addfile( UINT comboId, const TCHAR* defExt )
	{
		struct NewFileNameDlg A_FINAL: public DlgImpl
		{
			TCHAR name[MAX_PATH];
			NewFileNameDlg(HWND parent)
				: DlgImpl(IDD_NEWFILENAME)
			{
				name[0] = 0;
				GoModal(parent);
			}
			bool on_ok() override
			{
				GetItemText(IDC_NEWFILENAME_NAME, countof(name), name);
				return name[0] != 0;
			}
		} dlg(hwnd());

		if( dlg.endcode() != IDOK || !dlg.name[0] ) return;

		// Build filename: name.ext
		TCHAR fname[MAX_PATH];
		my_lstrcpys(fname, countof(fname)-4, dlg.name); // Leave room for .ext
		lstrcat(fname, TEXT("."));
		lstrcat(fname, defExt);

		// Create type/ directory if needed, then create file
		ki::Path typeDir = ki::Path(ki::Path::Exe) += TEXT("type");
		::CreateDirectory(typeDir.c_str(), NULL);
		ki::Path dest = (ki::Path(ki::Path::Exe) += TEXT("type\\")) += fname;
		HANDLE h = ::CreateFile(dest.c_str(), GENERIC_WRITE, 0, NULL,
		                        CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
		if( h == INVALID_HANDLE_VALUE ) return;

		// For .kwd files, write BOM + minimal template so GreenPad opens as UTF-16 LE
		// kwd format: line1=flags(case/q1/q2/esc), line2=block-open, line3=block-close, line4=line-comment
		if( lstrcmpi(defExt, TEXT("kwd")) == 0 )
		{
			static const unicode kKwdTemplate[] = {
				0xFEFF,                         // BOM
				L'0', L'\n',                    // flags: case-insensitive
				L'/', L'*', L'\n',              // block comment start
				L'*', L'/', L'\n',              // block comment end
				L'/', L'/', L'\n',              // line comment
			};
			DWORD written;
			::WriteFile(h, kKwdTemplate, sizeof(kKwdTemplate), &written, NULL);
		}
		// For .lay files, write default content
		else if( lstrcmpi(defExt, TEXT("lay")) == 0 )
		{
			LayData ld;
			ld.SetDefaults();
			my_lstrcpys( ld.fontName, LF_FACESIZE, cfg_.defaultFontName_ );
			ld.fontSize   = cfg_.defaultFontSize_;
			ld.fontWeight = cfg_.defaultFontWeight_;
			ld.fontFlags  = cfg_.defaultFontFlags_;
			unicode buf[1024];
			size_t len = ConfigManager::WriteLayBuf( buf, ld );
			DWORD written;
			static const unicode kBOM = 0xFEFF;
			::WriteFile(h, &kBOM, sizeof(unicode), &written, NULL);
			::WriteFile(h, buf, (DWORD)(len * sizeof(unicode)), &written, NULL);
		}
		::CloseHandle(h);

		// Add to combobox if not already listed, then select
		if( (int)SendMsgToItem(comboId, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)fname) == CB_ERR )
			SendMsgToItem(comboId, CB_ADDSTRING, 0, (LPARAM)fname);
		SendMsgToItem(comboId, CB_SELECTSTRING, (WPARAM)-1, (LPARAM)fname);
	}
	void on_delfile( UINT comboId )
	{
		TCHAR buf[MAX_PATH];
		if( !getComboBoxText(comboId, buf) || !buf[0] ) return;

		String msg = TEXT("[");
		msg += buf;
		msg += TEXT("]");
		msg += RzsString(IDS_OKTODEL).c_str();
		if( IDNO == MsgBox(msg.c_str(), RzsString(IDS_APPNAME).c_str(), MB_YESNO) ) return;

		ki::Path full = (ki::Path(ki::Path::Exe) += TEXT("type\\")) += buf;
		::DeleteFile(full.c_str());

		int sel = (int)SendMsgToItem(comboId, CB_GETCURSEL, 0, 0);
		if( sel != CB_ERR )
			SendMsgToItem(comboId, CB_DELETESTRING, (WPARAM)sel, 0);
		SendMsgToItem(comboId, CB_SETCURSEL, 0, 0);
	}

	void NewProcessFromComboBox( UINT idc )
	{
		TCHAR buf[MAX_PATH];
		if( getComboBoxText( idc, buf ) )
		{
			String cmd = TEXT("-c0 \"") + Path(Path::Exe);
			cmd += TEXT("type\\");
			cmd += buf;
			cmd += TEXT('\"');
			BootNewProcess( cmd.c_str() );
		}
	}

	bool on_command( UINT cmd, UINT id, HWND ctrl ) override
	{
		switch( cmd )
		{
		case LBN_SELCHANGE:
			SaveDt();
			SelDt( (ulong)SendMsgToItem( IDC_DOCTYPELIST, LB_GETCURSEL ) );
			break;
		default:
			switch( id )
			{
			case IDC_ADDKWD:
				on_addfile(IDC_PAT_KWD, TEXT("kwd"));
				break;
			case IDC_DELKWD:
				on_delfile(IDC_PAT_KWD);
				break;
			case IDC_EDITKWD:
				NewProcessFromComboBox(IDC_PAT_KWD);
				break;
			case IDC_ADDLAY:
				on_addfile(IDC_PAT_LAY, TEXT("lay"));
				break;
			case IDC_DELLAY:
				on_delfile(IDC_PAT_LAY);
				break;
			case IDC_EDITLAY:
				{
					TCHAR buf[MAX_PATH];
					if(getComboBoxText(IDC_PAT_LAY, buf) && buf[0])
						LayEditDlg(buf, hwnd(), cfg_);
				}
				break;
			case IDC_NEWDOCTYPE:
				on_newdoctype();
				break;
			case IDC_DELDOCTYPE:
				on_deldoctype();
				break;
			default:
				return false;
			}
			break;
		}
		return true;
	}

	bool on_ok() override
	{
		TCHAR buf[100];
		GetItemText(IDC_LATEST_NUM, countof(buf), buf);
		cfg_.mrus_ = String::GetInt(buf);
		cfg_.mrus_ = Min(Max(0, cfg_.mrus_), 20);

		if( isItemChecked(IDC_UNDOLIM1) )
		{
			cfg_.undoLimit_ = -1;
		}
		else
		{
			GetItemText(IDC_UNDO_CT, countof(buf), buf);
			cfg_.undoLimit_ = String::GetInt(buf);
		}

		GetItemText(IDC_TXTFILT, countof(buf), buf);
		cfg_.txtFilter_ = buf;

		GetItemText(IDC_EXTCMD, countof(buf), buf);
		cfg_.extCmd_ = buf;

		cfg_.openSame_            = isItemChecked(IDC_OPENSAME);
		cfg_.rememberWindowSize_  = isItemChecked(IDC_REMSIZE);
		cfg_.rememberWindowPlace_ = isItemChecked(IDC_REMPLACE);

		cfg_.countbyunicode_ = isItemChecked(IDC_COUNTBYLETTER);
		cfg_.newfileCharset_ = cfg_.GetCharSetList()[1+SendMsgToItem(IDC_NEWCS, CB_GETCURSEL)].ID;
		cfg_.newfileLB_ = (lbcode) SendMsgToItem(IDC_NEWLB, CB_GETCURSEL);
		size_t nfd_idx=SendMsgToItem(IDC_NEWDT, CB_GETCURSEL), nfd_cnt=1;
		cfg_.newfileDoctype_ = RzsString( IDS_DEFAULT ).c_str();

		SaveDt();
		cfg_.dtList_.DelAfter( ++cfg_.dtList_.begin() );
		for( DTI i=myDtl_.begin(), e=myDtl_.end(); i!=e; ++i, ++nfd_cnt )
		{
			cfg_.dtList_.Add( *i );
			if( nfd_idx == nfd_cnt )
				cfg_.newfileDoctype_ = i->name;
		}
		return true;
	}

private:
	ConfigManager& cfg_;
	ConfigManager::DtList myDtl_;
};

bool ConfigManager::DoDialog( const ki::Window& parent )
{
	LoadIni();
	{
		ConfigDlg dlg(*this, parent.hwnd());
		if( IDOK != dlg.endcode() )
			return false;
		curDt_ = dtList_.begin(); // for now
	}
	inichanged_=1;
	SaveIni();
	return true;
}



//-------------------------------------------------------------------------
// Process reading from *.lay file
//-------------------------------------------------------------------------

void ConfigManager::LoadLayout( ConfigManager::DocType* dt )
{
  // 1. As a default value...

	DtList::iterator ref = dtList_.begin();
	if( ref != dtList_.end() && ref->loaded )
	{
		// If default.lay is loaded, use it
		dt->vc        = ref->vc;
		dt->readOnlyBgColor = ref->readOnlyBgColor;
		dt->wrapWidth = ref->wrapWidth;
		dt->wrapType  = ref->wrapType;
		dt->wrapSmart = ref->wrapSmart;
		dt->showLN    = ref->showLN;
		dt->showUL    = ref->showUL;
		dt->fontCS    = ref->fontCS;
		dt->fontQual  = ref->fontQual;
	}
	else
	{
		// Load built-in default settings
		LayData ld;
		ld.SetDefaults();
		dt->vc.color[TXT] = ld.colors[0];
		dt->vc.color[KWD] = ld.colors[1];
		dt->vc.color[BG]  = ld.colors[2];
		dt->readOnlyBgColor = ld.colors[3];
		dt->vc.color[CMT] = ld.colors[4];
		dt->vc.color[CTL] = ld.colors[5];
		dt->vc.color[LN]  = ld.colors[6];
		dt->vc.SetTabStep( ld.tabSize );
		dt->vc.sc    = ld.scBits;
		dt->wrapWidth  = ld.wrapWidth;
		dt->wrapType   = ld.wrapType;
		dt->wrapSmart  = ld.wrapSmart;
		dt->showLN     = ld.showLN;
		dt->showUL     = ld.showUL;
		dt->fontCS     = defaultFontCS_;
		dt->fontQual   = ld.fontQual;

		dt->vc.SetFont( defaultFontName_, defaultFontSize_, dt->fontCS,
		                defaultFontWeight_, defaultFontFlags_ );
	}
	dt->loaded     = true;

  // 2. Loading from *.lay files
	unicode buf[512];
	size_t len = GetLayData( dt->layfile.c_str(), buf, countof(buf) );

	if( len )
	{
		// Initialise LayData from the step-1 result stored in dt.
		LayData ld;
		ld.colors[0] = dt->vc.color[TXT];
		ld.colors[1] = dt->vc.color[KWD];
		ld.colors[2] = dt->vc.color[BG];
		ld.colors[3] = dt->readOnlyBgColor;
		ld.colors[4] = dt->vc.color[CMT];
		ld.colors[5] = dt->vc.color[CTL];
		ld.colors[6] = dt->vc.color[LN];
		ld.fontName[0] = TEXT('\0');           // empty: set by ParseLayBuf only if ft= found
		ld.fontSize   = dt->vc.fontsize;
		ld.fontXWidth = dt->vc.fontwidth;
		ld.fontWeight = dt->vc.font.lfWeight;
		ld.fontFlags  = (BYTE)( (dt->vc.font.lfItalic   ? 1 : 0)
		                      | (dt->vc.font.lfUnderline ? 2 : 0)
		                      | (dt->vc.font.lfStrikeOut ? 4 : 0) );
		ld.fontCS   = DEFAULT_CHARSET;         // reset, as per original logic
		ld.fontQual = dt->fontQual;
		ld.tabSize  = dt->vc.tabstep;
		ld.scBits   = dt->vc.sc;
		ld.wrapType  = dt->wrapType;
		ld.wrapWidth = dt->wrapWidth;
		ld.wrapSmart = dt->wrapSmart;
		ld.showLN   = dt->showLN;
		ld.showUL   = dt->showUL;

		ParseLayBuf( buf, len, ld );

		// Apply results back to dt.
		dt->vc.color[TXT] = ld.colors[0];
		dt->vc.color[KWD] = ld.colors[1];
		dt->vc.color[BG]  = ld.colors[2];
		dt->readOnlyBgColor = ld.colors[3];
		dt->vc.color[CMT] = ld.colors[4];
		dt->vc.color[CTL] = ld.colors[5];
		dt->vc.color[LN]  = ld.colors[6];
		dt->fontCS   = ld.fontCS;
		dt->fontQual = ld.fontQual;
		dt->vc.SetTabStep( ld.tabSize );
		dt->vc.sc    = ld.scBits;
		dt->wrapType  = ld.wrapType;
		dt->wrapWidth = ld.wrapWidth;
		dt->wrapSmart = ld.wrapSmart;
		dt->showLN   = ld.showLN;
		dt->showUL   = ld.showUL;
		if( ld.fontName[0] != TEXT('\0') && ld.fontSize > 0 )
			dt->vc.SetFont( ld.fontName, ld.fontSize, ld.fontCS,
			                ld.fontWeight, ld.fontFlags, ld.fontXWidth, ld.fontQual );
	}

	// Apply global EOL symbol settings (from INI or built-in defaults)
	dt->vc.eolSym[0] = eolSym_[0];
	dt->vc.eolSym[1] = eolSym_[1];
	dt->vc.eolSym[2] = eolSym_[2];
}

// Try to open a file in the type\ folder and fallback to
size_t ConfigManager::GetLayData(const TCHAR *name, unicode *buf, size_t buf_len)
{
	size_t len = 0;
	Path full_filename = (Path(Path::Exe) += TEXT("type\\")) += name;

//	if( !buf || buf_len == 0 )
//	{
//		// Return 1 if exists 0 otherwise
//		if( full_filename.isFile() )
//			return 1;
//
//		IniFile ini;
//		TCHAR tmp[4];
//		// Here GetPrivateProfileSection will return 2 if section exists and 0 if it does not.
//		return countof(tmp)-2 == GetPrivateProfileSection(name, tmp, countof(tmp), ini.getName() );
//	}

	if( full_filename.isFile() )
	{
		TextFileR tf( UTF16LE );
		if( tf.Open( full_filename.c_str() ) )
		{
			// Read the whole file at once.
			len = tf.ReadBuf( buf, buf_len-1 );
			buf[len] = L'\0'; // NULL terminate in case.

			return len;
		}
	}

	// file not found in the type directorry,
	// look for a section in the main ini file.
	IniFile ini;
	len = GetPrivateProfileStringW( L"DocType", name, L"", buf, buf_len, ini.getName() );

	return len;
}



//-------------------------------------------------------------------------
// Reading/writing from *.ini files
//-------------------------------------------------------------------------

static const TCHAR s_sharedConfigSection[] = TEXT("SharedConfig");

void ConfigManager::SaveFontToLayFile( const TCHAR* layfile, const TCHAR* fontName,
                                       short fontSize, LONG fontWeight, BYTE fontFlags,
                                       uchar fontCS, int fontQual )
{
	if( !layfile || !layfile[0] ) return;

	// --- Read current lay file settings, then override font with new values ---
	LayData ld;
	ld.SetDefaults();

	unicode buf[512];
	size_t len = GetLayData( layfile, buf, countof(buf) );
	if( len ) ParseLayBuf( buf, len, ld );

	// Override font fields with the values supplied by the caller.
	// fx= (fontXWidth) is intentionally kept as read from file.
	my_lstrcpys( ld.fontName, LF_FACESIZE, fontName );
	ld.fontSize   = fontSize;
	ld.fontWeight = fontWeight;
	ld.fontFlags  = fontFlags;
	ld.fontCS     = fontCS;
	ld.fontQual   = fontQual;

	// --- Write back ---
	ki::Path full = (ki::Path(ki::Path::Exe) += TEXT("type\\")) += layfile;
	unicode out[1024];
	size_t outlen = WriteLayBuf( out, ld );

	HANDLE h = ::CreateFile(full.c_str(), GENERIC_WRITE, 0, NULL,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if( h == INVALID_HANDLE_VALUE ) return;
	DWORD written;
	static const unicode kBOM = 0xFEFF;
	::WriteFile(h, &kBOM, sizeof(unicode), &written, NULL);
	::WriteFile(h, out, (DWORD)(outlen*sizeof(unicode)), &written, NULL);
	::CloseHandle(h);
}

void ConfigManager::SetTempFont( const TCHAR* name, short size, uchar charset,
                                  LONG weight, BYTE flags, int quality )
{
	curDt_->vc.SetFont( name, size, charset, weight, flags, 0, quality );

	// Update runtime defaults (fallback for LayEditDlg and built-in LoadLayout path)
	my_lstrcpys( defaultFontName_, countof(defaultFontName_), name );
	defaultFontSize_   = size;
	defaultFontWeight_ = weight;
	defaultFontFlags_  = flags;
	defaultFontCS_     = charset;

	// Persist font to the current layout file
	const TCHAR* layfile = curDt_->layfile.len() > 0
	                       ? curDt_->layfile.c_str() : TEXT("default.lay");
	SaveFontToLayFile( layfile, name, size, weight, flags, charset, quality );
}

void ConfigManager::LoadIni()
{
	ki::IniFile ini_;
	inichanged_=0;

	// Reading common settings section
	sharedConfigMode_ = ini_.SetSectionAsUserNameIfNotShared( s_sharedConfigSection );

	// Common settings
	zoom_      = (short)Clamp( 0, ini_.GetInt( TEXT("Zoom"), 100 ), 990 );
	undoLimit_ = ini_.GetInt( TEXT("UndoLimit"), -1 );
	txtFilter_ = ini_.GetStr( TEXT("TxtFilter"),
		TEXT("*.txt;*.htm;*.html;*.css;*.js;*.d;*.c;*.cpp;*.cc;*.cxx;*.h;*.hpp;*.php;*.php3;*.ini;*.log;*.inf") );
	extCmd_    = ini_.GetStr( TEXT("ExtCmd"), TEXT("cmd.exe /k cd \"%D\"") );
	helpCmd_   = ini_.GetStr( TEXT("HelpCmd"), TEXT("") );
	openSame_  = ini_.GetBool( TEXT("OpenSame"), false );
	countbyunicode_ = ini_.GetBool( TEXT("CountUni"), true );
	bool havestb = true;
	showStatusBar_ = ini_.GetBool( TEXT("StatusBar"), havestb );

	dateFormat_   = ini_.GetStr( TEXT("DateFormat"), TEXT("HH:mm yyyy/MM/dd") );

	// wnd
	rememberWindowSize_  = ini_.GetBool( TEXT("RememberWindowSize"), false );
	rememberWindowPlace_ = ini_.GetBool( TEXT("RememberWindowPos"), false );

	static const RECT defpos = { CW_USEDEFAULT, CW_USEDEFAULT, 0, 0 };
	ini_.GetRect( TEXT("WndPos"), &wndPos_, &defpos );
	// If the saved position is off all current monitors (e.g. after removing a
	// secondary display), discard the position but preserve the window size.
	if( rememberWindowPlace_ && wndPos_.left != (LONG)CW_USEDEFAULT )
	{
		const int w = wndPos_.right  - wndPos_.left;
		const int h = wndPos_.bottom - wndPos_.top;
		RECT titleStrip = {
			wndPos_.left,
			wndPos_.top,
			wndPos_.right,
			wndPos_.top + ::GetSystemMetrics(SM_CYCAPTION)
		};
		if( ::MonitorFromRect(&titleStrip, MONITOR_DEFAULTTONULL) == NULL )
		{
			// Position is off-screen: reset to default, keep size if valid.
			wndPos_.left   = (w > 0 && h > 0) ? 0 : (LONG)CW_USEDEFAULT;
			wndPos_.top    = (w > 0 && h > 0) ? 0 : (LONG)CW_USEDEFAULT;
			wndPos_.right  = (w > 0 && h > 0) ? w : 0;
			wndPos_.bottom = (w > 0 && h > 0) ? h : 0;
		}
	}
	if( rememberWindowSize_ )
		wndM_ = ini_.GetBool( TEXT("WndM"), false );
	// Exit with the ESC key?
	useQuickExit_ = ini_.GetBool( TEXT("QuickExit"), false );
	// Use the old Windows 3.x Open/Save dialog style?
	warnOnModified_    = ini_.GetBool( TEXT("WarnOnModified"), true );

	// Print Margins
	SetRect(&rcPMargins_, 500, 500, 500, 500);
	ini_.GetRect( TEXT("PMargin"), &rcPMargins_, &rcPMargins_);

	// TODO: MRU
	mrus_ = ini_.GetInt( TEXT("MRU"), 0 );
	mrus_ = Min(Max(0, mrus_), 20);

	// External filter history
	for (int i = 0; i < kFilterHistoryMax; ++i) {
		TCHAR key[20];
		wsprintf(key, TEXT("FilterCmd%d"), i + 1);
		filterHistory_[i] = ini_.GetStr(key, TEXT(""));
	}
	for (int i = 0; i < kFilterPinnedMax; ++i) {
		TCHAR key[20];
		wsprintf(key, TEXT("FilterPin%d"), i + 1);
		pinnedHistory_[i] = ini_.GetStr(key, TEXT(""));
	}

	language_ = ini_.GetStr( TEXT("Language"), TEXT("") );
	keyMap_   = ini_.GetStr( TEXT("KeyMap"), TEXT("") ); // Cannot be modified from the GUI

	// New file related
	newfileCharset_ = ini_.GetInt( TEXT("NewfileCharset"), charSets_.defaultCs() );
	if(newfileCharset_ == -1) newfileCharset_ = 1252; // 1.07.4 bugfix
	int neededCP = TextFileR::neededCodepage(newfileCharset_);
	if( neededCP > 0 && !::IsValidCodePage(neededCP) )
		newfileCharset_ = ::GetACP();
	newfileDoctype_ = ini_.GetStr( TEXT("NewfileDoctype"), RzsString( IDS_DEFAULT ).c_str() );
	newfileLB_      = (lbcode) ini_.GetInt( TEXT("NewfileLB"), CRLF );
	if( (UINT)newfileLB_ > (UINT)CRLF )
		newfileLB_ = CRLF; // It is used as an array index

	// EOL symbols (hidden ini parameters; default U+2193 ↓ for all)
	// Values are specified as "U+XXXX" (1-4 hex digits), e.g. EolSymLF=U+2193
	{
		static const TCHAR* kKeys[3] = {
			TEXT("EolSymCR"), TEXT("EolSymLF"), TEXT("EolSymCRLF")
		};
		for( int i = 0; i < 3; ++i )
		{
			ki::String s = ini_.GetStr( kKeys[i], TEXT("") );
			unicode ch = L'\x2193'; // default: ↓
			const TCHAR* p = s.c_str();
			if( (p[0]==L'U'||p[0]==L'u') && p[1]==L'+' )
			{
				p += 2;
				unsigned val = 0; int nd = 0;
				for( ; nd < 4 && *p; ++nd, ++p )
				{
					TCHAR c = *p;
					if     ( c>=L'0' && c<=L'9' ) val = val*16 + (c-L'0');
					else if( c>=L'A' && c<=L'F' ) val = val*16 + (c-L'A'+10);
					else if( c>=L'a' && c<=L'f' ) val = val*16 + (c-L'a'+10);
					else { nd = 0; break; } // invalid digit → ignore
				}
				if( nd > 0 ) ch = (unicode)val;
			}
			eolSym_[i] = ch;
		}
	}
	// The default doctype was loaded before LoadIni() updated eolSym_,
	// so sync eolSym_ into it now.
	{
		DtList::iterator def = dtList_.begin();
		if( def != dtList_.end() && def->loaded )
		{
			def->vc.eolSym[0] = eolSym_[0];
			def->vc.eolSym[1] = eolSym_[1];
			def->vc.eolSym[2] = eolSym_[2];
		}
	}

	// Clear all numbers other than 0 in the document type list
	dtList_.DelAfter( ++dtList_.begin() );
	ReadAllDocTypes( ini_.getName() );

	LOGGER( "ConfigManager::LoadIni() LOADED!" );
}

void ConfigManager::ReadAllDocTypes( const TCHAR *ininame )
{
	static const char s_defaultIni[] = "\0";

	DocType d;
	// [DocType]
	// 1=Asm...
	// 2=...
	// ...
	DWORD seclen = 0;
	DWORD buflen = 4096 / sizeof(TCHAR);
	TCHAR *sec = NULL;
	while(1)
	{
		sec = (TCHAR *)TS.alloc( buflen * sizeof(TCHAR) );
		if( !sec ) break;
		seclen = GetPrivateProfileSection( TEXT("DocType"), sec, buflen, ininame );
		if(seclen == buflen-2)
		{
			TS.freelast( sec, buflen * sizeof(TCHAR) );
			buflen <<= 1;
			continue;
		}
		break;
	}
	if (seclen == 0 || !sec)
	{
		if(!sec)
		{
			buflen = countof(s_defaultIni);
			sec = (TCHAR*)TS.alloc( buflen * sizeof(TCHAR) );
			if(!sec) return;
		}
		for( size_t i=0; i<countof(s_defaultIni); i++)
			sec[i] = s_defaultIni[i];
		seclen = countof(s_defaultIni)-1;
	}

	TCHAR *p=sec, *end = p + seclen;

	for( ; p < end && *p; )
	{
		// Only numbered entries (1=..., 2=...) are document types
		if( !( TEXT('0') <= *p && *p <= TEXT('9') ) )
		{
			while( p<end && *p ) p++; // go to end of string
			p++; // skip NUL
			continue;
		}

		while( *p != TEXT('=') && p < end ) p++;
		if( *p != TEXT('=') )
			break;
		p++;

		if( !*p )
			break;

		// 4 Coma separated values to split ie:
		// 1=Assembly,program.lay,asm.kwd,.*\.asm$
		size_t i=0;
		const TCHAR *substrings[3] = { TEXT(""), TEXT(""), TEXT("") };
		for( size_t j=0; j<countof(substrings) && p[i] ; )
		{
			if( p[i] == TEXT(',') )
			{
				p[i] = TEXT('\0');
				substrings[j++] = &p[++i];
			}
			else
				++i;
		}

		// actually read that document type
		d.name      = p;
		d.layfile   = *substrings[0] ? substrings[0] : TEXT("default.lay");
		d.kwdfile   = substrings[1];
		d.pattern   = substrings[2];

		dtList_.Add( d );

		p += i;
		while( p<end && *p ) p++; // go to end of string
		p++; // skip NUL
	}
	TS.freelast( sec, buflen * sizeof(TCHAR) );
}

void ConfigManager::SaveIni()
{
	if(!inichanged_)
		return;
	inichanged_=0;

	ki::IniFile ini_;
	if( Path::isReadOnly( ini_.getName() ) )
		return;

	// [DocType]
	TCHAR strnum[ULONG_DIGITS+1];
	String tmp;
	ulong ct=1;
	for(DtList::iterator i=++dtList_.begin(); i!=dtList_.end(); ++i )
	{
		// X=Name,Layout.lay,Kewords.kwd,.*\.extension$
		tmp = i->name.c_str(); tmp += TEXT(',');
		tmp += i->layfile;     tmp += TEXT(',');
		tmp += i->kwdfile;     tmp += TEXT(',');
		tmp += i->pattern;
		ini_.PutStrinSect( Ulong2lStr(strnum, ct), TEXT("DocType"), tmp.c_str() );
		++ct; // Next DocType
	}
	ini_.PutStrinSect( Ulong2lStr(strnum, ct), TEXT("DocType"), TEXT("") );

	// Remove stale entries left over from a previously longer list.
	{
		TCHAR nextnum[ULONG_DIGITS+1];
		TCHAR val[16];
		static const TCHAR kSentinel[] = TEXT("\x01");
		for (ulong del = ct + 1; ; ++del)
		{
			::GetPrivateProfileString(TEXT("DocType"), Ulong2lStr(nextnum, del),
			                         kSentinel, val, countof(val), ini_.getName());
			if (lstrcmp(val, kSentinel) == 0)
				break;
			::WritePrivateProfileString(TEXT("DocType"), nextnum, NULL, ini_.getName());
		}
	}


	// Write section for common settings
	ini_.SetSectionAsUserNameIfNotShared( s_sharedConfigSection );

	// Common settings
	ini_.PutInt( TEXT("Zoom"), zoom_ );
	ini_.PutInt( TEXT("UndoLimit"), undoLimit_ );
	ini_.PutStr( TEXT("TxtFilter"), txtFilter_.c_str() );
	ini_.PutStr( TEXT("ExtCmd"), extCmd_.c_str() );
	ini_.PutBool( TEXT("OpenSame"), openSame_ );
	ini_.PutBool( TEXT("CountUni"), countbyunicode_ );
	ini_.PutBool( TEXT("StatusBar"), showStatusBar_ );

	// Cannot be modified from the GUI
	// ini_.PutStr( TEXT("DateFormat"), dateFormat_.c_str() );

	// Wnd
	ini_.PutBool( TEXT("RememberWindowSize"), rememberWindowSize_ );
	ini_.PutBool( TEXT("RememberWindowPos"), rememberWindowPlace_ );
	if (rememberWindowPlace_ || rememberWindowSize_) {
		//RECT rc = { wndX_, wndY_, wndW_, wndH_ };
		ini_.PutRect( TEXT("WndPos"), &wndPos_ );
		if (rememberWindowSize_)
			ini_.PutBool( TEXT("WndM"), wndM_ );
	}
	// Exit with the ESC key? (Cannot Not yet be modified from GUI)
	// ini_.PutBool(TEXT("QuickExit"), useQuickExit_);

	ini_.PutStr( TEXT("Language"), language_.c_str() );

	// New file related
	ini_.PutInt( TEXT("NewfileCharset"), newfileCharset_ );
	ini_.PutStr( TEXT("NewfileDoctype"), newfileDoctype_.c_str() );
	ini_.PutInt( TEXT("NewfileLB"),      newfileLB_      );

	// Print Margins
	ini_.PutRect( TEXT("PMargin"), &rcPMargins_);

	// MRU
	ini_.PutInt( TEXT("MRU"), mrus_ );

	// External filter history
	for (int i = 0; i < kFilterHistoryMax; ++i) {
		TCHAR key[20];
		wsprintf(key, TEXT("FilterCmd%d"), i + 1);
		ini_.PutStr(key, filterHistory_[i].c_str());
	}
	for (int i = 0; i < kFilterPinnedMax; ++i) {
		TCHAR key[20];
		wsprintf(key, TEXT("FilterPin%d"), i + 1);
		ini_.PutStr(key, pinnedHistory_[i].c_str());
	}
}



//-------------------------------------------------------------------------
// [Recently used files] related
//-------------------------------------------------------------------------

namespace {
	static const TCHAR* const s_mrulock = TEXT("GreenPad_MRUMutex");
}

bool ConfigManager::AddMRU( const ki::Path& fname )
{
	if(!mrus_) return false;

	// Update MRU list in memory
	{
		int i;
		for( i=0; i<mrus_; ++i ) // countof(mru_)
			if( mru_[i] == fname )
			{++i; break;}

		for( --i; i>0; --i )
			mru_[i] = mru_[i-1];
		mru_[0] = fname;
	}

	ki::IniFile ini;
	// Save to ini
	{ // Restrict Mutex context
		Mutex mx(s_mrulock);
		if( mx.isLocked() )
		{
			ini.SetSectionAsUserName();
			TCHAR key[3+INT_DIGITS+1];
			my_lstrcpy( key, TEXT("MRU") );
			for( int i=0; i<mrus_; ++i )
			{
				my_lstrcpy( key+3, SInt2Str(i+1).c_str() );
				ini.PutPath( key, mru_[i] );
			}
		}
	}

	return true;
}

void ConfigManager::AddFilterHistory( const ki::String& cmd )
{
	// Skip if already in the pinned list
	if (IsFilterPinned(cmd)) return;

	// Find existing entry
	int found = -1;
	for (int i = 0; i < kFilterHistoryMax; ++i) {
		if (lstrcmp(filterHistory_[i].c_str(), cmd.c_str()) == 0) {
			found = i;
			break;
		}
	}
	if (found == 0) return; // Already at top

	// Shift down
	int limit = (found >= 0) ? found : kFilterHistoryMax - 1;
	for (int i = limit; i > 0; --i)
		filterHistory_[i] = filterHistory_[i-1];
	filterHistory_[0] = cmd;

	inichanged_ = 1;
	SaveIni();
}

void ConfigManager::RemoveFilterHistory( const ki::String& cmd )
{
	int found = -1;
	for (int i = 0; i < kFilterHistoryMax; ++i) {
		if (lstrcmp(filterHistory_[i].c_str(), cmd.c_str()) == 0) {
			found = i;
			break;
		}
	}
	if (found < 0) return;

	for (int i = found; i < kFilterHistoryMax - 1; ++i)
		filterHistory_[i] = filterHistory_[i+1];
	filterHistory_[kFilterHistoryMax - 1] = ki::String();

	inichanged_ = 1;
	SaveIni();
}

void ConfigManager::SwapFilterHistory( int i, int j )
{
	if (i < 0 || i >= kFilterHistoryMax) return;
	if (j < 0 || j >= kFilterHistoryMax) return;
	ki::String tmp = filterHistory_[i];
	filterHistory_[i] = filterHistory_[j];
	filterHistory_[j] = tmp;
	inichanged_ = 1;
	SaveIni();
}

bool ConfigManager::IsFilterPinned( const ki::String& cmd ) const
{
	for (int i = 0; i < kFilterPinnedMax; ++i)
		if (pinnedHistory_[i].len() > 0 &&
		    lstrcmp(pinnedHistory_[i].c_str(), cmd.c_str()) == 0)
			return true;
	return false;
}

void ConfigManager::AddPinned( const ki::String& cmd )
{
	if (IsFilterPinned(cmd)) return;

	// Remove from regular history without a separate SaveIni call
	int found = -1;
	for (int i = 0; i < kFilterHistoryMax; ++i) {
		if (lstrcmp(filterHistory_[i].c_str(), cmd.c_str()) == 0) {
			found = i;
			break;
		}
	}
	if (found >= 0) {
		for (int i = found; i < kFilterHistoryMax - 1; ++i)
			filterHistory_[i] = filterHistory_[i+1];
		filterHistory_[kFilterHistoryMax - 1] = ki::String();
	}

	// Insert at front of pinned list
	for (int i = kFilterPinnedMax - 1; i > 0; --i)
		pinnedHistory_[i] = pinnedHistory_[i-1];
	pinnedHistory_[0] = cmd;

	inichanged_ = 1;
	SaveIni();
}

void ConfigManager::RemovePinned( const ki::String& cmd )
{
	int found = -1;
	for (int i = 0; i < kFilterPinnedMax; ++i) {
		if (lstrcmp(pinnedHistory_[i].c_str(), cmd.c_str()) == 0) {
			found = i;
			break;
		}
	}
	if (found < 0) return;

	for (int i = found; i < kFilterPinnedMax - 1; ++i)
		pinnedHistory_[i] = pinnedHistory_[i+1];
	pinnedHistory_[kFilterPinnedMax - 1] = ki::String();

	inichanged_ = 1;
	SaveIni();
}

void ConfigManager::SwapPinned( int i, int j )
{
	if (i < 0 || i >= kFilterPinnedMax) return;
	if (j < 0 || j >= kFilterPinnedMax) return;
	ki::String tmp = pinnedHistory_[i];
	pinnedHistory_[i] = pinnedHistory_[j];
	pinnedHistory_[j] = tmp;
	inichanged_ = 1;
	SaveIni();
}

int ConfigManager::SetUpMRUMenu( HMENU m, UINT id )
{
	if (!mrus_) return 0; // Nothing to do

	ki::IniFile ini;
	// read from ini
	{ // Restrict Mutex context
		Mutex mx(s_mrulock);
		if( mx.isLocked() )
		{
			ini.SetSectionAsUserName();
			TCHAR key[3+INT_DIGITS+1];
			my_lstrcpy( key, TEXT("MRU") );
			for( int i=0; i<mrus_; ++i )
			{
				my_lstrcpy( key+3, SInt2Str(i+1).c_str() );
				mru_[i] = ini.GetPath(key, TEXT("") );
			}
		}
	}

	// Delete all items
	while( ::DeleteMenu( m, 0, MF_BYPOSITION ) );

	// Menu construction
	enum { MAX_ENTRY_LEN = 60 };
	TCHAR buf[MAX_ENTRY_LEN+INT_DIGITS+4];
	buf[0] = TEXT('&');
	for( int i=0; i<mrus_; ++i )
	{
		if( i>=mrus_ || mru_[i].len()==0 )
		{
			if( i==0 )
			{
				::InsertMenu( m, i, MF_BYPOSITION|MF_GRAYED, id, TEXT("no files") );
			}
			break;
		}
		TCHAR *end = my_lstrkpy( buf+1, SInt2Str(i+1).c_str() );
		*end++ = TEXT(' ');
		mru_[i].CompactIfPossible( end, MAX_ENTRY_LEN );
		::InsertMenu( m, i, MF_BYPOSITION, id + i, buf );
	}
	return mrus_;
}

Path ConfigManager::GetMRU( int no ) const
{
	return (0<=no && no<mrus_ ? mru_[no] : Path());
}


//-------------------------------------------------------------------------
// Window size restoration process
//-------------------------------------------------------------------------

void ConfigManager::RememberWnd( const ki::Window* wnd )
{
	if( this->rememberWindowPlace_ || this->rememberWindowSize_ )
	{
		WINDOWPLACEMENT wp; wp.length = sizeof(wp);
		::GetWindowPlacement( wnd->hwnd(), &wp );

		if( wp.showCmd==SW_SHOWNORMAL || wp.showCmd == SW_MAXIMIZE )
			wndM_ = (wp.showCmd == SW_MAXIMIZE);
		if( wp.showCmd==SW_SHOWNORMAL )
		{
			wnd->getPos(&wndPos_);
		}
		inichanged_=1;
		// SaveIni();
	}
}

//-------------------------------------------------------------------------
// Creating a [Document Type] submenu
//-------------------------------------------------------------------------

void ConfigManager::SetDocTypeMenu( HMENU m, UINT idstart )
{
	// Delete all items
	while( ::DeleteMenu( m, 0, MF_BYPOSITION ) );

	DtList::iterator i=dtList_.begin(), e=dtList_.end();
	for( int ct=0; i!=e; ++i, ++ct )
	{
		::InsertMenu( m, ct, MF_BYPOSITION|(i==curDt_ ? MFS_CHECKED : MFS_UNCHECKED)
					, idstart + ct, const_cast<TCHAR*>(i->name.c_str()) );
	}
}

void ConfigManager::SetDocTypeByMenu( int pos, HMENU m )
{
	int ct=0;
	DtList::iterator i=dtList_.begin(), e=dtList_.end();
	for( ; i!=e; ++i, ++ct )
	{
		if( ct == pos )
		{
			curDt_ = i;
			LoadLayout( &*curDt_ );
			::CheckMenuItem( m, ct, MF_BYPOSITION|MF_CHECKED);
		}
		else
		{
			::CheckMenuItem( m, ct, MF_BYPOSITION|MF_UNCHECKED);
		}
	}
}

void ConfigManager::CheckMenu( HMENU m, int pos )
{
	int ct=0;
	DtList::iterator i=dtList_.begin(), e=dtList_.end();
	for( ; i!=e; ++i, ++ct )
	{
		if( ct == pos )
		{
			::CheckMenuItem( m, ct, MF_BYPOSITION|MF_CHECKED);
		}
		else
		{
			::CheckMenuItem( m, ct, MF_BYPOSITION|MF_UNCHECKED);
		}
	}
}
