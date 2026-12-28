#include "kilib/stdafx.h"
#include "kilib/path.h"
#include "PcreSearch.h"

#define PCRE2_CODE_UNIT_WIDTH 16
#include "pcre2.h"



//=========================================================================
// Function pointer types for dynamic DLL loading
//=========================================================================

typedef pcre2_code_16*       (*Fn_compile)(PCRE2_SPTR16, PCRE2_SIZE, uint32_t, int*, PCRE2_SIZE*, pcre2_general_context_16*);
typedef pcre2_match_data_16* (*Fn_mdata_create)(const pcre2_code_16*, pcre2_general_context_16*);
typedef int                  (*Fn_match)(const pcre2_code_16*, PCRE2_SPTR16, PCRE2_SIZE, PCRE2_SIZE, uint32_t, pcre2_match_data_16*, pcre2_match_context_16*);
typedef PCRE2_SIZE*          (*Fn_ovector)(pcre2_match_data_16*);
typedef void                 (*Fn_mdata_free)(pcre2_match_data_16*);
typedef void                 (*Fn_code_free)(pcre2_code_16*);
typedef int                  (*Fn_config)(uint32_t, void*);

static HMODULE         s_hDll         = NULL;
static Fn_compile      s_compile      = NULL;
static Fn_mdata_create s_mdata_create = NULL;
static Fn_match        s_match        = NULL;
static Fn_ovector      s_ovector      = NULL;
static Fn_mdata_free   s_mdata_free   = NULL;
static Fn_code_free    s_code_free    = NULL;
static Fn_config       s_config       = NULL;
static bool            s_tried        = false;

static bool LoadPcre2Dll()
{
	if( s_tried ) return s_hDll != NULL;
	s_tried = true;

	// Load only from the exe directory; a bare name would also search
	// the current directory and PATH.
	const ki::Path dllPath = ki::Path(ki::Path::Exe) + TEXT("pcre2-16.dll");
	if( !dllPath.exist() ) return false;
	s_hDll = ::LoadLibrary( dllPath.c_str() );
	if( !s_hDll ) return false;

	s_compile      = (Fn_compile)      ::GetProcAddress( s_hDll, "pcre2_compile_16" );
	s_mdata_create = (Fn_mdata_create) ::GetProcAddress( s_hDll, "pcre2_match_data_create_from_pattern_16" );
	s_match        = (Fn_match)        ::GetProcAddress( s_hDll, "pcre2_match_16" );
	s_ovector      = (Fn_ovector)      ::GetProcAddress( s_hDll, "pcre2_get_ovector_pointer_16" );
	s_mdata_free   = (Fn_mdata_free)   ::GetProcAddress( s_hDll, "pcre2_match_data_free_16" );
	s_code_free    = (Fn_code_free)    ::GetProcAddress( s_hDll, "pcre2_code_free_16" );
	s_config       = (Fn_config)       ::GetProcAddress( s_hDll, "pcre2_config_16" );

	if( !s_compile || !s_mdata_create || !s_match ||
	    !s_ovector || !s_mdata_free   || !s_code_free )
	{
		::FreeLibrary( s_hDll );
		s_hDll = NULL;
		return false;
	}
	return true;
}



//=========================================================================

bool PcreSearch::IsAvailable()
{
	return LoadPcre2Dll();
}

bool PcreSearch::GetVersionStr( wchar_t* buf, int bufSize )
{
	if( !LoadPcre2Dll() || !s_config ) return false;
	wchar_t tmp[64];
	if( s_config( PCRE2_CONFIG_VERSION, tmp ) < 0 ) return false;
	// Remove the date part of the version string (e.g. "10.45 2024-06-18")
	for( wchar_t* p = tmp; *p; ++p )
		if( *p == ' ' ) { *p = '\0'; break; }
	::lstrcpynW( buf, tmp, bufSize );
	return true;
}

PcreSearch::PcreSearch( const unicode* pattern, bool caseSensitive, bool down )
	: re_     ( NULL )
	, mdata_  ( NULL )
	, caseS_  ( caseSensitive )
	, down_   ( down )
	, valid_  ( false )
	, last_rc_( 0 )
{
	if( !LoadPcre2Dll() ) return;

	int errcode;
	PCRE2_SIZE erroffset;
	uint32_t options = PCRE2_UTF | PCRE2_MULTILINE;
	if( !caseS_ )
		options |= PCRE2_CASELESS;

	re_ = s_compile(
		(PCRE2_SPTR16)pattern,
		PCRE2_ZERO_TERMINATED,
		options,
		&errcode,
		&erroffset,
		NULL );

	if( re_ )
	{
		mdata_ = s_mdata_create( (pcre2_code_16*)re_, NULL );
		valid_ = ( mdata_ != NULL );
	}
}

PcreSearch::~PcreSearch()
{
	if( mdata_ ) s_mdata_free( (pcre2_match_data_16*)mdata_ );
	if( re_ )    s_code_free( (pcre2_code_16*)re_ );
}



//=========================================================================

static inline bool isHigh( unicode c ) { return 0xD800<=c && c<=0xDBFF; }
static inline bool isLow ( unicode c ) { return 0xDC00<=c && c<=0xDFFF; }

// Index of the first unpaired surrogate at or after i, or len
static ulong FindLoneSurrogate( const unicode* str, ulong len, ulong i )
{
	for( ; i<len; ++i )
		if( isHigh(str[i]) && i+1<len && isLow(str[i+1]) )
			++i;
		else if( isHigh(str[i]) || isLow(str[i]) )
			break;
	return i;
}

bool PcreSearch::Search(
	const unicode* str, ulong len, ulong stt, ulong* mbg, ulong* med )
{
	last_rc_ = 0;
	if( !valid_ || stt > len )
		return false;

	// PCRE2 refuses the whole line if it has an unpaired surrogate.
	// Search a copy with U+FFFD instead: the positions are the same.
	ulong bad = FindLoneSurrogate( str, len, 0 );
	if( bad == len )
		return SearchValid( str, len, stt, mbg, med );

	unicode* copy = (unicode*)malloc( len * sizeof(unicode) );
	if( !copy )
		return false;
	memmove( copy, str, len * sizeof(unicode) );
	for( ; bad<len; bad=FindLoneSurrogate( str, len, bad+1 ) )
		copy[bad] = 0xFFFD;
	const bool found = SearchValid( copy, len, stt, mbg, med );
	free( copy );
	return found;
}

// Match at or after pos. str must be valid UTF-16.
bool PcreSearch::Match( const unicode* str, ulong len, ulong pos,
	bool anchored, ulong* mbg, ulong* med )
{
	const int rc = s_match(
		(pcre2_code_16*)re_,
		(PCRE2_SPTR16)str, (PCRE2_SIZE)len,
		(PCRE2_SIZE)pos,
		PCRE2_NO_UTF_CHECK | (anchored ? PCRE2_ANCHORED : 0),
		(pcre2_match_data_16*)mdata_,
		NULL );
	if( rc < 0 )
		return false;

	// \K inside a lookaround can put the start after the end.
	const PCRE2_SIZE* ov = s_ovector( (pcre2_match_data_16*)mdata_ );
	if( ov[0] > ov[1] || ov[1] > len )
		return false;
	last_rc_ = (ulong)rc;
	*mbg = (ulong)ov[0];
	*med = (ulong)ov[1];
	return true;
}

bool PcreSearch::SearchValid(
	const unicode* str, ulong len, ulong stt, ulong* mbg, ulong* med )
{
	#define MIDPAIR(i) ( 0<(i) && (i)<len && isLow(str[i]) )
	if( down_ )
	{
		// Forward: find first match at or after stt
		if( MIDPAIR(stt) )
			++stt;
		return Match( str, len, stt, false, mbg, med );
	}

	// Reverse: find the last match starting at or before stt.
	// One forward search tells quickly whether there is any.
	if( !Match( str, len, 0, false, mbg, med ) || *mbg > stt )
		return false;
	for( ulong pos=stt; ; --pos )
	{
		if( !MIDPAIR(pos) && Match( str, len, pos, true, mbg, med ) && *mbg <= stt )
			return true;
		if( pos == 0 )
			return false;
	}
	#undef MIDPAIR
}



//=========================================================================

ulong PcreSearch::captureCount() const
{
	return last_rc_ > 1 ? last_rc_ - 1 : 0;
}

bool PcreSearch::getCapture( ulong n, ulong* mbg, ulong* med ) const
{
	if( !valid_ || !mdata_ || n >= last_rc_ )
		return false;

	PCRE2_SIZE* ov = s_ovector( (pcre2_match_data_16*)mdata_ );
	if( ov[2*n] == PCRE2_UNSET || ov[2*n+1] == PCRE2_UNSET )
		return false;

	*mbg = (ulong)ov[2*n];
	*med = (ulong)ov[2*n+1];
	return true;
}
