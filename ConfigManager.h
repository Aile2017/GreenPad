#ifndef AFX_ONFIGMANAGER_H__9243DE9D_0F70_40F8_8F90_55436B952B37__INCLUDED_
#define AFX_ONFIGMANAGER_H__9243DE9D_0F70_40F8_8F90_55436B952B37__INCLUDED_
#include "editwing/editwing.h"
#include "OpenSaveDlg.h"
#include "kilib/registry.h"

void SetFontSize(LOGFONT *font, HDC hDC, int fsiz, int fx);

// application message
#define GPM_MRUCHANGED WM_APP+0

//=========================================================================
// Intermediate data structure holding all .lay file fields.
// Used as a common representation between the parser, writer, and
// the runtime (ConfigManager::DocType) / dialog (LayEditDlg).
//=========================================================================
struct LayData
{
	COLORREF colors[7];            // [0]=TXT [1]=KWD [2]=BG [3]=RO [4]=CMT [5]=CTL [6]=LN
	TCHAR    fontName[LF_FACESIZE];
	int      fontSize;
	LONG     fontWeight;           // FW_DONTCARE = not specified
	BYTE     fontFlags;            // bit0=italic bit1=underline bit2=strikeout
	int      fontCS;               // lfCharSet  (cs=)
	int      fontQual;             // lfQuality  (fq=)
	int      fontXWidth;           // lfWidth    (fx=)
	int      tabSize;
	int      scBits;               // bit0=EOF bit1=EOL bit2=TAB bit3=HSP bit4=ZSP
	int      wrapType;             // -1=none 0=right-edge N>0=fixed-width
	int      wrapWidth;
	bool     wrapSmart;            // true=word-wrap false=char-wrap
	bool     showLN;
	bool     showUL;               // underline the caret line (ul=)

	// Apply built-in defaults for colour and layout fields.
	// Font fields (fontName/fontSize) are left zeroed; the caller is
	// responsible for filling them from the runtime font state.
	void SetDefaults();
};

//=========================================================================
//@{ @pkg Gp.Main //@}
//@{
//	Centralized management of settings
//
//	Calling SetDocType switches the active document type and updates
//	all document-type-dependent settings accordingly.
//@}
//=========================================================================

class ConfigManager
{
public:

	ConfigManager() A_COLD;
	~ConfigManager() A_COLD;

	//@{ Load document type for file with specified name //@}
	int SetDocType( const ki::Path& fname )  A_COLD;

	//@{ Load document type with specified number //@}
	void SetDocTypeByMenu( int pos, HMENU m )  A_COLD;

	//@{ Load document type with specified name //@}
	bool SetDocTypeByName( const ki::String& nam )  A_COLD;

	//@{Create menu item //@}
	void SetDocTypeMenu( HMENU m, UINT idstart )  A_COLD;

	//@{Modify menu item check //@}
	void CheckMenu( HMENU m, int pos )  A_COLD;

	//@{ Display settings dialog //@}
	bool DoDialog( const ki::Window& parent )  A_COLD;

	static size_t GetLayData(const TCHAR *name, unicode *buf, size_t buf_len);
	static void   ParseLayBuf(unicode* buf, size_t len, LayData& out) A_COLD;
	static size_t WriteLayBuf(unicode* out, const LayData& d) A_COLD;

public:

	//@{ Undo count limit //@}
	inline int undoLimit() const { return undoLimit_; }

	//@{ How to count the number of characters //@}
	inline bool countByUnicode() const { return countbyunicode_; }

	//@{ Setting the filter to be displayed in the open/save dialog //@}
	inline const ki::String& txtFileFilter() const { return txtFilter_; }

	//@{ Number of characters to wrap when specifying number of characters //@}
	inline short wrapWidth() const { return curDt_->wrapWidth; }

	//@{ Get smart warp flag //@}
	inline bool wrapSmart() const { return curDt_->wrapSmart; }

	//@{ Wrapping method //@}
	inline short wrapType() const { return curDt_->wrapType>0 ? wrapWidth() : curDt_->wrapType; }

	//@{ Display line number? //@}
	inline bool showLN() const { return curDt_->showLN; }

	//@{ Underline the caret line? //@}
	inline bool showUL() const { return curDt_->showUL; }

	//@{Display color, font, etc. //@}
	inline const editwing::VConfig& vConfig() const { return curDt_->vc; }
	void SetTempFont( const TCHAR* name, short size, uchar charset,
	                  LONG weight=FW_DONTCARE, BYTE flags=0, int quality=DEFAULT_QUALITY ) A_COLD;
	inline COLORREF readOnlyBgColor() const { return curDt_->readOnlyBgColor; }

	//@{ keyword file name (full path) //@}
	inline ki::Path kwdFile() const
		{
		ki::Path p(ki::Path::Exe);
		p += TEXT("type\\");
		p += curDt_->kwdfile;
		return p;
		}

	//@{ Current document type name //@}
	inline const ki::String& GetDocTypeName() const { return curDt_->name; }

	//@{ External command executable //@}
	inline const ki::Path& extCmd() const { return extCmd_; }

	//@{ Help external command executable //@}
	inline const ki::Path& helpCmd() const { return helpCmd_; }

	//@{ Open in same window mode //@}
	inline bool openSame() const { return openSame_; }

	//@{Status bar display //@}
	inline bool showStatusBar() const { return showStatusBar_; }
	inline void ShowStatusBarSwitch() { showStatusBar_ = !showStatusBar_; inichanged_=1; SaveIni(); }

	//@{ date //@}
	inline const ki::String& dateFormat() const { return dateFormat_; }

public:
	//@{Character code index of new file //@}
	inline int GetNewfileCsi() const { return charSets_.findCsi( newfileCharset_ ); }

	//@{ Line break code for new file //@}
	inline ki::lbcode GetNewfileLB() const { return newfileLB_; }

public:
	//@{ Add to [Recent Files] //@}
	bool AddMRU( const ki::Path& fname )  A_COLD;

	//@{ Building the Recent Files menu //@}
	int SetUpMRUMenu( HMENU m, UINT id )  A_COLD;

	//@{ Get [recently used files] //@}
	ki::Path GetMRU( int no ) const A_COLD;

	//@{ External filter command history //@}
	enum { kFilterHistoryMax = 20, kFilterPinnedMax = 10 };
	inline const ki::String& filterHistory(int i) const { return filterHistory_[i]; }
	inline const ki::String& filterPinned(int i)  const { return pinnedHistory_[i]; }
	void AddFilterHistory( const ki::String& cmd ) A_COLD;
	void RemoveFilterHistory( const ki::String& cmd ) A_COLD;
	void SwapFilterHistory( int i, int j ) A_COLD;
	void AddPinned( const ki::String& cmd ) A_COLD;
	void RemovePinned( const ki::String& cmd ) A_COLD;
	bool IsFilterPinned( const ki::String& cmd ) const;
	void SwapPinned( int i, int j ) A_COLD;

	//@{ Get list of supported character sets //@}
	inline CharSetList& GetCharSetList() { return charSets_; }

public:
	//@{ Window position/size restoration processing //@}
	inline int GetWndX() const { return rememberWindowPlace_ ? wndPos_.left : CW_USEDEFAULT; }
	inline int GetWndY() const { return rememberWindowPlace_ ? wndPos_.top : CW_USEDEFAULT; }
	inline int GetWndW() const {
		if (rememberWindowSize_ || rememberWindowPlace_)
			return wndPos_.right - wndPos_.left;
		// Even when neither flag is set, use the ini-stored size if valid.
		// This lets a previously saved size serve as the default.
		if (wndPos_.right > wndPos_.left)
			return wndPos_.right - wndPos_.left;
		return CW_USEDEFAULT;
	}
	inline int GetWndH() const {
		if (rememberWindowSize_ || rememberWindowPlace_)
			return wndPos_.bottom - wndPos_.top;
		if (wndPos_.bottom > wndPos_.top)
			return wndPos_.bottom - wndPos_.top;
		return CW_USEDEFAULT;
	}
	inline bool GetWndM() const { return rememberWindowSize_ && wndM_; }
	void RememberWnd( const ki::Window* wnd );
	inline const RECT *PMargins() const { return &rcPMargins_; }
	inline void SetPrintMargins(const RECT *rc) { CopyRect(&rcPMargins_, rc); inichanged_=1; SaveIni(); }
	inline bool useQuickExit() const { return useQuickExit_; }
	inline bool warnOnModified() const { return warnOnModified_; }
	inline short GetZoom() const { return zoom_; };
	inline void SetZoom(short zoom) { zoom_ = zoom; inichanged_ = true; };

	inline const ki::String& GetKeyMap() const { return keyMap_; }
	inline const ki::String& GetLanguage() const { return language_; }
	inline void SetLanguage(const ki::String& lang) { language_ = lang; inichanged_ = 1; }

private:

	CharSetList charSets_;

	// Overall settings
	int        undoLimit_;
	ki::String txtFilter_;
	ki::Path   extCmd_;
	ki::Path   helpCmd_;
	ki::String dateFormat_;
//	ki::String timeFormat_;
//	bool datePrior_;

	short      zoom_;
	ki::String language_;
	ki::String keyMap_;
	bool       sharedConfigMode_;
	bool       inichanged_; // keep track of save to ini.

	bool       openSame_;
	bool       countbyunicode_;
	bool       showStatusBar_;
	bool       rememberWindowSize_;
	bool       rememberWindowPlace_;
	bool       useQuickExit_;
	bool       warnOnModified_;

	// Window size memory
	bool wndM_; // maximized?
	RECT wndPos_;

	// List of document types
	struct DocType
	{
		// Definition file name etc.
		ki::String        name;
		ki::String        pattern;
		ki::String        kwdfile;
		ki::String        layfile;

		// Setting items
		editwing::VConfig vc;
		COLORREF          readOnlyBgColor;
		short             wrapWidth;
		signed char       wrapType;
		bool              wrapSmart;
		bool              showLN;
		bool              showUL;
		uchar             fontCS;
		uchar             fontQual;
		bool              loaded;
	};
	typedef ki::olist<DocType> DtList;

	DtList           dtList_;
	DtList::iterator curDt_;

	RECT rcPMargins_;

	// list of recently used files
	int mrus_;
	ki::Path mru_[20];

	// external filter command history
	ki::String filterHistory_[kFilterHistoryMax];
	ki::String pinnedHistory_[kFilterPinnedMax];

	// New file related
	int        newfileCharset_;
	ki::String newfileDoctype_;
	ki::lbcode newfileLB_;

private:

	void LoadIni() A_COLD;
	void SaveIni() A_COLD;
	void SaveFontToLayFile( const TCHAR* layfile, const TCHAR* fontName,
	                        short fontSize, LONG fontWeight, BYTE fontFlags,
	                        uchar fontCS=DEFAULT_CHARSET, int fontQual=DEFAULT_QUALITY ) A_COLD;
	void ReadAllDocTypes( const TCHAR *ininame ) A_COLD;
	void LoadLayout( DocType* dt ) A_COLD;
	bool MatchDocType( const unicode* fname, const unicode* pat );

	// EOL symbols (hidden ini parameters: EolSymCR/EolSymLF/EolSymCRLF)
	unicode eolSym_[3];

	// Default font (runtime-only fallback; not persisted to ini)
	TCHAR defaultFontName_[LF_FACESIZE];
	short defaultFontSize_;
	LONG  defaultFontWeight_;  // FW_DONTCARE=0 means normal
	BYTE  defaultFontFlags_;   // bit0=italic, bit1=underline, bit2=strikeout
	uchar defaultFontCS_;      // lfCharSet

private:

	friend struct ConfigDlg;
	friend struct LayEditDlg;
	NOCOPY(ConfigManager);
};

//=========================================================================

#endif // AFX_ONFIGMANAGER_H__9243DE9D_0F70_40F8_8F90_55436B952B37__INCLUDED_
