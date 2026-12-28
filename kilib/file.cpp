#include "stdafx.h"
#include "file.h"
#include "app.h"
#include "path.h"
using namespace ki;

static TCHAR *GetUNCPath(const TCHAR *ifn)
{
	if(!ifn) return NULL;
	// Actually for GetFullPathName it is not needed to
	// add the funny \\?\ prefix to get the full path name.
	// However we add it in to the buffer for future uses...
	// also we should not add it if it is alrady an UNC
	// and we should prefix with \\?\UNC\ in case of Network path
	ULONG len = GetFullPathName(ifn, 0, 0, 0);
	if (len > MAX_PATH) // len includes the terminating '\0'.
	{
		TCHAR *buf = (TCHAR *)malloc((len + 16) * sizeof(TCHAR));
		if (!buf) return const_cast<TCHAR*>(ifn);
		int buffstart = 0;
		if (ifn[0] == '\\' && ifn[1] == '\\')
		{
			if (ifn[2] == '?') {
				// Already an UNC...
				buffstart = 0;
			} else {
				// Network path "\\server\share" style...
				buf[0] = '\\'; buf[1] = '\\';  buf[2] = '?'; buf[3] = '\\';
				buf[4] = 'U'; buf[5] = 'N';
				buffstart = 6;
			}
		}
		else
		{
			// Relative or non UNC path.
			buf[0] = '\\'; buf[1] = '\\';  buf[2] = '?'; buf[3] = '\\';
			buffstart = 4;
		}
		// Get the real pathname this time...
		ULONG nlen = GetFullPathName(ifn, len, &buf[buffstart], NULL);
		if (nlen)
		{
			// We got the FullPathName
			if (buffstart == 6) {
				buf[6] = 'C'; // Network path set again the C from \\?\UNC
			} else if (buffstart == 4 && buf[4] == '\\' && buf[5] == '\\') {
				// it was a relative network path,
				// so now it is in the \\?\\\server\share format (BAD).
				// shift the full path two char to the right.
				int i = nlen + buffstart;
				for (; i > 4; i--) { buf[i+2] = buf[i]; }
				// Add UNC so that we have \\?\UNC\server\share
				buf[4] = 'U'; buf[5] = 'N'; buf[6] = 'C';
			}
			return buf;
		}
		else
		{
			// Unable to get full path name for ifn
			free( buf );
		}
	}
	return (TCHAR *)ifn;
}

HANDLE CreateFileUNC(
	LPCTSTR fname,
	DWORD dwDesiredAccess,
	DWORD dwShareMode,
	LPSECURITY_ATTRIBUTES lpSecurityAttributes,
	DWORD dwCreationDisposition,
	DWORD dwFlagsAndAttributes,
	HANDLE hTemplateFile)
{
	TCHAR *UNCPath = GetUNCPath(fname); // may return fname!

	// Open file read-only
	HANDLE hFile = ::CreateFile(
		UNCPath,
		dwDesiredAccess,
		dwShareMode,
		lpSecurityAttributes,
		dwCreationDisposition,
		dwFlagsAndAttributes,
		hTemplateFile
	);
	if( UNCPath != fname ) // Was allocated...
		free( UNCPath );
	return hFile;
}

DWORD GetFileAttributesUNC(LPCTSTR fname)
{
	TCHAR *UNCPath = GetUNCPath(fname); // may return fname!
	DWORD ret = ::GetFileAttributes(UNCPath);
	if( UNCPath != fname ) // Was allocated...
		free( UNCPath );
	return ret;
}

//=========================================================================

bool FileR::Open( const TCHAR* fname, bool always)
{
//	MessageBox(NULL, fname, fname, MB_OK);
	Close();

	// Open file read-only
	// |FILE_FLAG_NO_BUFFERING
	handle_ = ::CreateFileUNC(fname, GENERIC_READ,
		FILE_SHARE_READ|FILE_SHARE_WRITE,
		NULL, always? OPEN_ALWAYS: OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,
		NULL
	);
	if( handle_ == INVALID_HANDLE_VALUE )
	{
		#ifdef _DEBUG
		TCHAR msg[300];
		::wsprintf( msg, TEXT("CreateFile(%s) failed #%d"), fname, ::GetLastError() );
		::MessageBox( NULL,msg,TEXT("Debug"),0 );
		#endif
		return false;
	}

	// get size
	size_t bytesToMap=0; // 0 => map all
	DWORD hisize=0;
	size_ = ::GetFileSize( handle_, &hisize );
#ifdef WIN64
	// in 64 bit mode, we can try to Map a huge file.
	// size_ must combine lo and hi size
	size_ = size_ | (((size_t)hisize) << 32);
#else
	// in 32 bit mode we cannot map a file larger than 2GB
	if( hisize || size_ >= 0x80000000 )
	{
		int yesno = MessageBox(
			GetActiveWindow(),
			TEXT("File is too large to be loaded!\nRetry loading the 1st 64KB only?\nBE CAREFUL NOT TO ERASE THE FILE!!!!"),
			Path::name(fname),
			MB_ABORTRETRYIGNORE|MB_TASKMODAL);
		if( yesno == IDRETRY )
			size_ = bytesToMap = 1<<16;
		else if (yesno == IDABORT)
			return false;
	}
#endif


	if( size_==0 )
	{
		// Files with 0 bytes cannot be mapped, so avoid them appropriately.
		basePtr_ = &size_;
	}
	else
	{
		// Create a mapping object
		fmo_ = ::CreateFileMapping( handle_, NULL, PAGE_READONLY, 0, 0, NULL );
		if( fmo_ == NULL )
		{
			// Just close the file handle and exit with error.
			#ifdef _DEBUG
			TCHAR msg[300];
			::wsprintf( msg, TEXT("CreateFileMapping(%s) failed #%d"), fname, ::GetLastError() );
			::MessageBox( NULL,msg,TEXT("Debug"),0 );
			#endif
			::CloseHandle( handle_ );
			handle_ = INVALID_HANDLE_VALUE;
			return false;
		}

		// view
		basePtr_ = ::MapViewOfFile( fmo_, FILE_MAP_READ, 0, 0, bytesToMap );
		if( basePtr_ == NULL )
		{
			#ifdef _DEBUG
			TCHAR msg[300];
			::wsprintf( msg, TEXT("MapViewOfFile(%s) failed #%d"), fname, ::GetLastError() );
			::MessageBox( NULL,msg,TEXT("Debug"),0 );
			#endif
			::CloseHandle( fmo_ );
			fmo_ = NULL;
			::CloseHandle( handle_ );
			handle_ = INVALID_HANDLE_VALUE;
			return false;
		}
	}
	return true;
}

void FileR::Close()
{
	if( handle_ != INVALID_HANDLE_VALUE )
	{
		// If you haven't done weird mapping, release it here.
		if( basePtr_ != &size_ )
			::UnmapViewOfFile( const_cast<void*>(basePtr_) );
		basePtr_ = NULL;

		if( fmo_ != NULL )
			::CloseHandle( fmo_ );
		fmo_ = NULL;

		::CloseHandle( handle_ );
		handle_ = INVALID_HANDLE_VALUE;
	}

}



//=========================================================================

FileW::FileW()
	: handle_( INVALID_HANDLE_VALUE )
	, buf_   ( (uchar *)malloc( sizeof(uchar) * BUFSIZE ) )
	, bPos_  ( 0 )
	, err_   ( 0 )
{
}

FileW::~FileW()
{
	Close();
	free( buf_ );
}

void FileW::Flush()
{
	// After an error the rest is dropped, Close() reports it.
	if( bPos_ && !err_ )
	{
		DWORD written = 0;
		if( !::WriteFile( handle_, buf_, (DWORD)bPos_, &written, NULL ) )
		{
			err_ = ::GetLastError();
			if( !err_ ) err_ = ERROR_WRITE_FAULT;
		}
		else if( written != bPos_ )
			err_ = ERROR_DISK_FULL;
	}
	bPos_ = 0;
}

bool FileW::Open( const TCHAR* fname, bool creat )
{
	if( buf_==NULL ) // Internal buffer allocation failed!
		return false;
	Close();

	TCHAR *UNCPath = GetUNCPath(fname); // may return fname!

	// Check for readonly flag
	DWORD fattr = GetFileAttributes(UNCPath);
	if( fattr == 0xFFFFFFFF )
	{ // File does not exist!
		fattr = FILE_ATTRIBUTE_NORMAL;
	}
	else if( fattr&FILE_ATTRIBUTE_READONLY )
	{
		if( IDYES==::MessageBox(NULL, TEXT("Read-Only file!\nRemove attribute to allow Writting?")
				, NULL, MB_YESNO|MB_TASKMODAL|MB_TOPMOST) )
		{
			SetFileAttributes(UNCPath, fattr&~FILE_ATTRIBUTE_READONLY);
			fattr = GetFileAttributes(UNCPath); // To be sure...
		}
	}
	// If file does not exist, use normal attributes.

	// Open file for writing only
	handle_ = ::CreateFile( UNCPath,
		GENERIC_WRITE, FILE_SHARE_READ, NULL,
		creat ? CREATE_ALWAYS : OPEN_EXISTING,
		fattr | FILE_FLAG_SEQUENTIAL_SCAN, NULL );

	if( UNCPath != fname ) // Was allocated...
		free( UNCPath );

	if( handle_ == INVALID_HANDLE_VALUE )
	{
		// MessageBox(NULL, TEXT("Error opening file for write"), NULL, MB_OK);
		return false;
	}

	bPos_ = 0;
	err_ = 0;
	return true;
}

bool FileW::Close()
{
	if( handle_ != INVALID_HANDLE_VALUE )
	{
		Flush();
		if( !::CloseHandle( handle_ ) && !err_ )
			err_ = ::GetLastError();
		handle_ = INVALID_HANDLE_VALUE;
	}
	if( err_ )
		::SetLastError( err_ );
	return err_ == 0;
}

void FileW::Write( const void* dat, size_t siz )
{
	const uchar* udat = static_cast<const uchar*>(dat);

	while( (BUFSIZE-bPos_) <= siz )
	{
		memmove( buf_+bPos_, udat, BUFSIZE-bPos_ );
		siz  -= (BUFSIZE-bPos_);
		udat += (BUFSIZE-bPos_);
		bPos_ = BUFSIZE;
		Flush();
	}

	memmove( buf_+bPos_, udat, siz );
	bPos_ += siz;
}

void FileW::WriteC( const uchar ch )
{
	if( (BUFSIZE-bPos_) <= 1 )
		Flush();

	buf_[bPos_++] = ch;
}

void FileW::WriteInCodepageFromUnicode( int cp, const unicode* str, size_t len )
{
	size_t bremain;
	while( (bremain = BUFSIZE-bPos_) <= len<<2 )
	{	// While the remaining number of bytes is less than 4x len

		size_t uniwrite = (bremain>>2) - (0xD800 <= str[(bremain>>2)-1] && str[(bremain>>2)-1] <= 0xDBFF);

		// Fill the buffer to the end (kinda).
		bPos_ += ::WideCharToMultiByte( cp, 0, str, uniwrite, reinterpret_cast<char*>(buf_+bPos_), bremain, NULL, NULL ) ;
		len  -= uniwrite;
		str  += uniwrite;

		Flush();
	}

	// We have room to write len bytes directly to the tail of the buffer.
	bPos_ += ::WideCharToMultiByte( cp, 0, str, len, reinterpret_cast<char*>(buf_+bPos_), bremain, NULL, NULL ) ;
}


//=========================================================================

static bool HasSameOwner( const TCHAR* a, const TCHAR* b )
{
	DWORD sa[64], sb[64], need; // Self-relative descriptor with one SID
	PSID oa=NULL, ob=NULL;
	BOOL def;
	const bool ra = ::GetFileSecurity( a, OWNER_SECURITY_INFORMATION, sa, sizeof(sa), &need )
	             && ::GetSecurityDescriptorOwner( sa, &oa, &def ) && oa;
	const bool rb = ::GetFileSecurity( b, OWNER_SECURITY_INFORMATION, sb, sizeof(sb), &need )
	             && ::GetSecurityDescriptorOwner( sb, &ob, &def ) && ob;
	if( !ra || !rb )
		return ra == rb; // No owners on this file system
	return ::EqualSid( oa, ob ) != FALSE;
}

bool ki::CreateTempForReplace( const TCHAR* fname, TCHAR (&tmp)[MAX_PATH] )
{
	const DWORD attr = ::GetFileAttributes( fname );
	if( attr == INVALID_FILE_ATTRIBUTES
	 || (attr & (FILE_ATTRIBUTE_READONLY|FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) )
		return false;

	// The folder may allow replacing a file that we may not write to,
	// so check the file itself. Also look for hard links.
	HANDLE h = ::CreateFile( fname, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return false;
	BY_HANDLE_FILE_INFORMATION bi;
	const bool plain = ::GetFileType( h ) == FILE_TYPE_DISK
		&& ::GetFileInformationByHandle( h, &bi ) && bi.nNumberOfLinks == 1;
	::CloseHandle( h );
	if( !plain )
		return false;

	TCHAR dir[MAX_PATH];
	TCHAR* name = NULL;
	const DWORD len = ::GetFullPathName( fname, countof(dir), dir, &name );
	if( len == 0 || len >= countof(dir) || !name )
		return false;
	for( const TCHAR* p=name; *p; ++p )
		if( *p == TEXT(':') ) // Alternate stream
			return false;
	*name = TEXT('\0');

	if( !::GetTempFileName( dir, TEXT("gp"), 0, tmp ) )
		return false;
	if( !HasSameOwner( fname, tmp ) )
	{
		::DeleteFile( tmp );
		return false;
	}
	return true;
}

bool ki::ReplaceByTemp( const TCHAR* fname, const TCHAR* tmp )
{
	// The data must reach the disk before the swap does.
	HANDLE h = ::CreateFile( tmp, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
	if( h == INVALID_HANDLE_VALUE )
		return false;
	const BOOL synced = ::FlushFileBuffers( h );
	::CloseHandle( h );
	if( !synced )
		return false;

	const DWORD attr = ::GetFileAttributes( fname );
	if( !::ReplaceFile( fname, tmp, NULL, 0, NULL, NULL ) )
	{
		// It can fail after having removed the original.
		if( ::GetFileAttributes( fname ) != INVALID_FILE_ATTRIBUTES
		 || !::MoveFile( tmp, fname ) )
			return false;
	}
	if( attr != INVALID_FILE_ATTRIBUTES && attr != ::GetFileAttributes( fname ) )
		::SetFileAttributes( fname, attr );
	return true;
}
