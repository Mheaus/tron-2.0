#include "iltsound.h"
#include "SDL.h"
#include "wave.h"
#include <iostream>
#ifdef _LINUX
#include <AL/al.h>
#include <AL/alc.h>
#else
#include <al.h>
#include <alc.h>
#endif
#include <mpg123.h>
#ifdef USE_EAX20_HARDWARE_FILTERS
#if __has_include(<AL/efx.h>)
#include <AL/efx.h>
#else
#include <efx.h>
#endif
#endif
#include <algorithm>
#include <cmath>
#include <vector>

#include "timescale.h"

typedef sint16	S16;
typedef uint16	U16;
typedef sint32	S32;
typedef uint32	U32;
typedef lpvoid	PTR;

#define CHUNK_ID_RIFF			0x46464952	// 'RIFF'
#define CHUNK_ID_WAVE			0x45564157	// 'WAVE'
#define CHUNK_ID_FACT			0x74636166	// 'fact'
#define CHUNK_ID_DATA			0x61746164	// 'data'
#define CHUNK_ID_WAVH			0x68766177	// 'wavh'
#define CHUNK_ID_FMT			0x20746d66	// 'fmt'
#define CHUNK_ID_GUID			0x64697567	// 'guid'

enum
{
	PROVIDER_OPENAL = 0,
	NUM_PROVIDERS
};

#define MAX_USER_DATA_INDEX 7
#define	MAX_WAVE_STREAMS		16

#if 0
#define PRINTSTUB printf("STUB: %s in %s:%i\n", __FUNCTION__, __FILE__, __LINE__);
#else
#define PRINTSTUB
#endif

// The part of a buffer that repeats, extension AL_SOFT_loop_points.
#ifndef AL_LOOP_POINTS_SOFT
#define AL_LOOP_POINTS_SOFT 0x2015
#endif

// The middle of the pan range of the interface, 0 to 128.
#define SAMPLE_PAN_CENTER 64

//ADPCM decoding from https://github.com/dbry/adpcm-xq/
//see adpcm_license.txt for details.

/* step table */
static const uint16_t step_table[89] = {
    7, 8, 9, 10, 11, 12, 13, 14,
    16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66,
    73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658,
    724, 796, 876, 963, 1060, 1166, 1282, 1411,
    1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
    3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
    7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767
};

/* step index tables */
static const int index_table[] = {
    /* adpcm data size is 4 */
    -1, -1, -1, -1, 2, 4, 6, 8
};

#define CLIP(data, min, max) \
if ((data) > (max)) data = max; \
else if ((data) < (min)) data = min;

int adpcm_decode_block (int16_t *outbuf, const uint8_t *inbuf, size_t inbufsize, int channels)
{
    int ch, samples = 1, chunks;
    int32_t pcmdata[2];
    int8_t index[2];

    if (inbufsize < (uint32_t) channels * 4)
        return 0;

    for (ch = 0; ch < channels; ch++) {
        *outbuf++ = pcmdata[ch] = (int16_t) (inbuf [0] | (inbuf [1] << 8));
        index[ch] = inbuf [2];

        if (index [ch] < 0 || index [ch] > 88 || inbuf [3])     // sanitize the input a little...
            return 0;

        inbufsize -= 4;
        inbuf += 4;
    }

    chunks = inbufsize / (channels * 4);
    samples += chunks * 8;

    while (chunks--) {
        int ch, i;

        for (ch = 0; ch < channels; ++ch) {

            for (i = 0; i < 4; ++i) {
                int step = step_table [index [ch]], delta = step >> 3;

                if (*inbuf & 1) delta += (step >> 2);
                if (*inbuf & 2) delta += (step >> 1);
                if (*inbuf & 4) delta += step;
                if (*inbuf & 8) delta = -delta;

                pcmdata[ch] += delta;
                index[ch] += index_table [*inbuf & 0x7];
                CLIP(index[ch], 0, 88);
                CLIP(pcmdata[ch], -32768, 32767);
                outbuf [i * 2 * channels] = pcmdata[ch];

                step = step_table [index [ch]], delta = step >> 3;

                if (*inbuf & 0x10) delta += (step >> 2);
                if (*inbuf & 0x20) delta += (step >> 1);
                if (*inbuf & 0x40) delta += step;
                if (*inbuf & 0x80) delta = -delta;

                pcmdata[ch] += delta;
                index[ch] += index_table [(*inbuf >> 4) & 0x7];
                CLIP(index[ch], 0, 88);
                CLIP(pcmdata[ch], -32768, 32767);
                outbuf [(i * 2 + 1) * channels] = pcmdata[ch];

                inbuf++;
            }

            outbuf++;
        }

        outbuf += channels * 7;
    }

    return samples;
}

// Decodes an IMA ADPCM data chunk to 16-bit PCM. A short last block decodes its whole chunks.
// The fact sample count cuts the padding of the last block. The caller frees the result with delete [].
static char* DecodeIMAADPCM( const WAVEFORMATEX* pFormat, const void* pData, uint32 uiDataSize,
	uint32 uiFactSamples, uint32& uiPCMSize )
{
	const int nChannels = pFormat->nChannels;
	const uint32 uiBlockSize = pFormat->nBlockAlign;
	if( pData == NULL || ( nChannels != 1 && nChannels != 2 ) || uiBlockSize < ( uint32 )nChannels * 4 )
		return NULL;

	const uint32 uiSamplesPerBlock = ( uiBlockSize - nChannels * 4 ) * ( nChannels ^ 3 ) + 1;
	const uint32 uiBlocks = ( uiDataSize + uiBlockSize - 1 ) / uiBlockSize;
	char* pPCM = new char[ ( size_t )uiBlocks * uiSamplesPerBlock * nChannels * 2 ];
	int16_t* pOut = ( int16_t* )pPCM;
	const uint8_t* pIn = ( const uint8_t* )pData;
	uint32 uiSamples = 0;

	for( uint32 uiLeft = uiDataSize; uiLeft > 0; )
	{
		uint32 uiThisBlock = uiLeft < uiBlockSize ? uiLeft : uiBlockSize;
		int nDecoded = adpcm_decode_block( pOut + ( size_t )uiSamples * nChannels, pIn, uiThisBlock, nChannels );
		if( nDecoded <= 0 )
			break;
		uiSamples += nDecoded;
		pIn += uiThisBlock;
		uiLeft -= uiThisBlock;
	}

	if( uiFactSamples > 0 && uiFactSamples < uiSamples )
		uiSamples = uiFactSamples;
	if( uiSamples == 0 )
	{
		delete [] pPCM;
		return NULL;
	}

	uiPCMSize = uiSamples * nChannels * 2;
	return pPCM;
}

static WAVEFORMATEX PCMFormatOfADPCM( const WAVEFORMATEX* pADPCMFormat )
{
	WAVEFORMATEX pcmFormat;
	memset( &pcmFormat, 0, sizeof( pcmFormat ));
	pcmFormat.wFormatTag = WAVE_FORMAT_PCM;
	pcmFormat.nChannels = pADPCMFormat->nChannels;
	pcmFormat.nSamplesPerSec = pADPCMFormat->nSamplesPerSec;
	pcmFormat.wBitsPerSample = 16;
	pcmFormat.nBlockAlign = pcmFormat.nChannels * 2;
	pcmFormat.nAvgBytesPerSec = pcmFormat.nBlockAlign * pcmFormat.nSamplesPerSec;
	return pcmFormat;
}

#define OUTBUFF 1024
static char* mpeg3_decode(char* p, unsigned int length,
	unsigned int* uncompressedSize, WAVEFORMATEX* wfmt)
{
	mpg123_handle* handle;

	size_t size;
	char* newbuf;
	std::vector<char> test;
	unsigned char out[OUTBUFF]; /* output buffer */
	size_t len;
	int ret;
	handle = mpg123_new(NULL, &ret);
	long rate;
	int channels, enc;
	if(handle == NULL)
	{
		printf("Unable to create mpg123 handle: %s\n", mpg123_plain_strerror(ret));
		return NULL;
	}

	mpg123_param(handle, MPG123_FLAGS, MPG123_QUIET, 0.0);
	mpg123_open_feed(handle);

	if(handle == NULL)
	{
		return NULL;
	}

	/* Feed input chunk and get first chunk of decoded audio. */
	ret = mpg123_decode(handle,(unsigned char*)p,length,out,OUTBUFF,&size);
	if(ret == MPG123_NEW_FORMAT)
	{
		mpg123_getformat(handle, &rate, &channels, &enc);
		//printf( "New format: %li Hz, %i channels, encoding value %i\n", rate, channels, enc);
		wfmt->nChannels = channels;
		if (enc == MPG123_ENC_SIGNED_16)
		{
			wfmt->wBitsPerSample = 16;
		}
		else
		{
			//assume invalid for now
			wfmt->wBitsPerSample = 0;
		}
		wfmt->nSamplesPerSec = rate;
	}
	test.insert(test.end(), out, out + size);

	while(ret != MPG123_ERR && ret != MPG123_NEED_MORE)
	{
		ret = mpg123_decode(handle,NULL,0,out,OUTBUFF,&size);
		test.insert(test.end(), out, out + size);
	}

	if(ret == MPG123_ERR)
	{
		printf("mpg123 error: %s\n", mpg123_strerror(handle));
		mpg123_delete(handle);
		return NULL;
	}

	if (test.size() == 0)
	{
		mpg123_delete(handle);
		return NULL;
	}

	newbuf = new char[test.size()];
	memcpy(newbuf, test.data(), test.size() * sizeof(char));

	*uncompressedSize = (unsigned int)test.size();
	mpg123_delete(handle);

	return newbuf;
}

class COpenALSoundSys;

const char* SoundSampleFileName( const uintptr_t* pUserData );

// Logs an OpenAL error that a listener call left.
static void CheckALListener( const char* pszCall )
{
	ALenum error = alGetError( );
	if( error != AL_NO_ERROR )
		fprintf( stderr, "OpenAL error 0x%x after %s on the listener\n", error, pszCall );
}

struct COALSource
{
	COALSource()
	{
		alGetError();
		alGenSources(1, &m_hSrc);
		auto error = alGetError();
		if (error != AL_NO_ERROR)
			throw error;
	}
	~COALSource()
	{
		alDeleteSources(1, &m_hSrc);
	}

	void setBuffer(ALint openal_buffer)
	{
		alSourcei(m_hSrc, AL_BUFFER, openal_buffer);
	}
	void setPlayOffset(ALint offset)
	{
		alSourcei(m_hSrc, AL_BYTE_OFFSET, offset);
	}
	void setWorldPosition(const LTVector3f &pos)
	{
		alSource3f(m_hSrc, AL_POSITION, pos.x, pos.y, pos.z);
	}
private:
	ALuint m_hSrc;
};

#ifdef USE_EAX20_HARDWARE_FILTERS
// The room effect of the level: the reverb of EAX 2.0, made with the OpenAL extension EFX.
class CRoomEffect
{
public:
	bool Init( ALCdevice* pDevice );
	void Term( );
	bool IsAvailable( ) const { return m_hSlot != 0; }
	void Set( const LTFILTERREVERB* pReverb );
	void Apply( ALuint hSource, bool bRoom );

private:
	template< class T > static void Load( T& pFunction, const char* pszName ) { pFunction = ( T )alGetProcAddress( pszName ); }

	LPALGENEFFECTS					m_pGenEffects = nullptr;
	LPALDELETEEFFECTS				m_pDeleteEffects = nullptr;
	LPALEFFECTI						m_pEffecti = nullptr;
	LPALEFFECTF						m_pEffectf = nullptr;
	LPALGENFILTERS					m_pGenFilters = nullptr;
	LPALDELETEFILTERS				m_pDeleteFilters = nullptr;
	LPALFILTERI						m_pFilteri = nullptr;
	LPALFILTERF						m_pFilterf = nullptr;
	LPALGENAUXILIARYEFFECTSLOTS		m_pGenSlots = nullptr;
	LPALDELETEAUXILIARYEFFECTSLOTS	m_pDeleteSlots = nullptr;
	LPALAUXILIARYEFFECTSLOTI		m_pSloti = nullptr;

	ALuint	m_hSlot = 0;
	ALuint	m_hEffect = 0;
	ALuint	m_hDirect = 0;
	bool	m_bOn = false;
};

static CRoomEffect s_Room;

bool CRoomEffect::Init( ALCdevice* pDevice )
{
	if( !alcIsExtensionPresent( pDevice, "ALC_EXT_EFX" ))
	{
		printf( "OpenAL: no extension EFX, so there are no room effects\n" );
		return false;
	}

	Load( m_pGenEffects, "alGenEffects" );
	Load( m_pDeleteEffects, "alDeleteEffects" );
	Load( m_pEffecti, "alEffecti" );
	Load( m_pEffectf, "alEffectf" );
	Load( m_pGenFilters, "alGenFilters" );
	Load( m_pDeleteFilters, "alDeleteFilters" );
	Load( m_pFilteri, "alFilteri" );
	Load( m_pFilterf, "alFilterf" );
	Load( m_pGenSlots, "alGenAuxiliaryEffectSlots" );
	Load( m_pDeleteSlots, "alDeleteAuxiliaryEffectSlots" );
	Load( m_pSloti, "alAuxiliaryEffectSloti" );
	if( !m_pGenEffects || !m_pDeleteEffects || !m_pEffecti || !m_pEffectf || !m_pGenFilters || !m_pDeleteFilters ||
		!m_pFilteri || !m_pFilterf || !m_pGenSlots || !m_pDeleteSlots || !m_pSloti )
		return false;

	alGetError( );
	m_pGenEffects( 1, &m_hEffect );
	m_pEffecti( m_hEffect, AL_EFFECT_TYPE, AL_EFFECT_EAXREVERB );
	m_pGenFilters( 1, &m_hDirect );
	m_pFilteri( m_hDirect, AL_FILTER_TYPE, AL_FILTER_LOWPASS );
	m_pGenSlots( 1, &m_hSlot );
	const ALenum nError = alGetError( );
	if( nError != AL_NO_ERROR )
	{
		printf( "OpenAL error 0x%x: there are no room effects\n", nError );
		m_hSlot = 0;
		return false;
	}
	return true;
}

void CRoomEffect::Term( )
{
	if( m_hSlot != 0 )
	{
		m_pDeleteSlots( 1, &m_hSlot );
		m_pDeleteFilters( 1, &m_hDirect );
		m_pDeleteEffects( 1, &m_hEffect );
	}
	*this = CRoomEffect( );
}

// NULL turns the effect off. The levels of EAX are hundredths of a dB. The data hold some values outside of its range.
void CRoomEffect::Set( const LTFILTERREVERB* pReverb )
{
	if( m_hSlot == 0 )
		return;

	m_bOn = pReverb != NULL;
	if( !m_bOn )
	{
		m_pSloti( m_hSlot, AL_EFFECTSLOT_EFFECT, AL_EFFECT_NULL );
		CheckALListener( "alAuxiliaryEffectSloti" );
		return;
	}

	const uint32 uiFlags = pReverb->uiFilterParamFlags;
	auto Level = []( int nLevel ) { return powf( 10.0f, ( float )nLevel / 2000.0f ); };
	auto Put = [ this, uiFlags ]( uint32 uiFlag, ALenum nParam, float fValue, float fMin, float fMax )
	{
		if( uiFlags & uiFlag )
			m_pEffectf( m_hEffect, nParam, std::clamp( fValue, fMin, fMax ));
	};
	Put( SET_REVERB_ROOM, AL_EAXREVERB_GAIN, Level( pReverb->lRoom ), AL_EAXREVERB_MIN_GAIN, AL_EAXREVERB_MAX_GAIN );
	Put( SET_REVERB_ROOMHF, AL_EAXREVERB_GAINHF, Level( pReverb->lRoomHF ), AL_EAXREVERB_MIN_GAINHF, AL_EAXREVERB_MAX_GAINHF );
	Put( SET_REVERB_DECAYTIME, AL_EAXREVERB_DECAY_TIME, pReverb->fDecayTime, AL_EAXREVERB_MIN_DECAY_TIME, AL_EAXREVERB_MAX_DECAY_TIME );
	Put( SET_REVERB_DECAYHFRATIO, AL_EAXREVERB_DECAY_HFRATIO, pReverb->fDecayHFRatio, AL_EAXREVERB_MIN_DECAY_HFRATIO, AL_EAXREVERB_MAX_DECAY_HFRATIO );
	Put( SET_REVERB_REFLECTIONS, AL_EAXREVERB_REFLECTIONS_GAIN, Level( pReverb->lReflections ), AL_EAXREVERB_MIN_REFLECTIONS_GAIN, AL_EAXREVERB_MAX_REFLECTIONS_GAIN );
	Put( SET_REVERB_REFLECTIONSDELAY, AL_EAXREVERB_REFLECTIONS_DELAY, pReverb->fReflectionsDelay, AL_EAXREVERB_MIN_REFLECTIONS_DELAY, AL_EAXREVERB_MAX_REFLECTIONS_DELAY );
	Put( SET_REVERB_REVERB, AL_EAXREVERB_LATE_REVERB_GAIN, Level( pReverb->lReverb ), AL_EAXREVERB_MIN_LATE_REVERB_GAIN, AL_EAXREVERB_MAX_LATE_REVERB_GAIN );
	Put( SET_REVERB_REVERBDELAY, AL_EAXREVERB_LATE_REVERB_DELAY, pReverb->fReverbDelay, AL_EAXREVERB_MIN_LATE_REVERB_DELAY, AL_EAXREVERB_MAX_LATE_REVERB_DELAY );
	Put( SET_REVERB_DIFFUSION, AL_EAXREVERB_DIFFUSION, pReverb->fDiffusion, AL_EAXREVERB_MIN_DIFFUSION, AL_EAXREVERB_MAX_DIFFUSION );
	Put( SET_REVERB_AIRABSORPTIONHF, AL_EAXREVERB_AIR_ABSORPTION_GAINHF, powf( 10.0f, pReverb->fAirAbsorptionHF / 2000.0f ), AL_EAXREVERB_MIN_AIR_ABSORPTION_GAINHF, AL_EAXREVERB_MAX_AIR_ABSORPTION_GAINHF );
	// The size of the room is the density of the echoes: the relation of the EFX presets of the EAX rooms.
	Put( SET_REVERB_SIZE, AL_EAXREVERB_DENSITY, powf( pReverb->fSize, 3.0f ) / 16.0f, AL_EAXREVERB_MIN_DENSITY, AL_EAXREVERB_MAX_DENSITY );
	m_pFilterf( m_hDirect, AL_LOWPASS_GAIN, ( uiFlags & SET_REVERB_DIRECT ) ? std::min( Level( pReverb->lDirect ), 1.0f ) : 1.0f );
	m_pSloti( m_hSlot, AL_EFFECTSLOT_EFFECT, m_hEffect );
	CheckALListener( "the room effect" );
}

void CRoomEffect::Apply( ALuint hSource, bool bRoom )
{
	if( m_hSlot == 0 )
		return;

	const bool bOn = m_bOn && bRoom;
	alSourcei( hSource, AL_DIRECT_FILTER, bOn ? m_hDirect : AL_FILTER_NULL );
	alSource3i( hSource, AL_AUXILIARY_SEND_FILTER, bOn ? m_hSlot : AL_EFFECTSLOT_NULL, 0, AL_FILTER_NULL );
	CheckALListener( "the room effect of a source" );
}
#endif

//! CSample

class CSample
{
public:
	CSample( );
	virtual ~CSample( );
	void Reset( );
	bool Init( int& hResult, void* pDS, uint32 uiNumSamples,
		bool b3DBuffer, WAVEFORMATEX* pWaveFormat = NULL, LTSOUNDFILTERDATA* pFilterData = NULL );
	void Term( );
	void Restore( );
	bool Fill( );
	bool UsesLoopingBlock() { return m_bLoopBlock; }

//	===========================================================================
//	Incorporation of DSMStrm* required functionality
public:
	bool IsPlaying( );
	virtual void SetLooping( COpenALSoundSys* pSoundSys, bool bLoop );
	bool IsLooping( ) { return m_bLooping; }

	bool GetCurrentPosition( unsigned int* pdwPlayPos, unsigned int* pdwWritePos );
	virtual bool SetCurrentPosition( unsigned int dwStartOffset );
	bool SetMsPosition( S32 siMilliseconds );
	bool Play( );
	bool Stop( bool bReset = true );
	void SetPan( S32 siPan );
	void SetLoopBlock( S32 siStart, S32 siEnd, bool bEnable );
	void SetVolume( float fVolume );
	void SetGain( float fGain );
	bool Lock( unsigned int dwStartOffset, unsigned int dwLockAmount, void** ppChunk1, unsigned int* pdwChunkSize1,
		void** ppChunk2, unsigned int* pdwChunkSize2, unsigned int dwFlags );
	void Unlock( void* pChunk1, unsigned int dwChunkSize1, void* pChunk2, unsigned int dwChunkSize2 );
	void CheckAL( const char* pszCall );
	bool CreateSources( );

protected:
	void DeleteSources( );
	void KeepTail( );
	void DeleteTails( bool bAll );
	void SetSourceGain( ALuint hSource, float fGain );
	void ApplyGain( );
	// A sound with one channel and no place plays on two sources, one for each ear (see SetPan).
	void ApplyRoom( );
	bool IsPair( ) const { return !m_b3D && m_waveFormat.nChannels == 1; }
	ALsizei NumSources( ) const { return sources[1] != 0 ? 2 : 1; }


public:
	unsigned int m_dwPlayFlags;
//	===========================================================================

public:
	WAVEFORMATEX			m_waveFormat;
	ALenum					error;
	// The first source of the sound; the second one is the right ear of a pair.
	ALuint&					source;
	ALuint					sources[ 2 ];
	ALuint					buffer;
	char*					m_pSoundData;
	uint32					m_uiSoundDataLen;
	uintptr_t						m_userData[ MAX_USER_DATA_INDEX + 1 ];
	bool					m_bAllocatedSoundData;
	S32						m_nLoopStart;
	S32						m_nLoopEnd;
	bool					m_bLoopBlock;
	int32					m_nLastPlayPos;
	bool					m_bLooping;
	float					m_fVolume;
	float					m_fPitch;
	S32						m_siPan;
	bool					m_b3D;
	// Sources of earlier starts that still sound (see SetSampleOverlap).
	bool					m_bOverlap;
	std::vector<ALuint>		m_aTails;
	// The room effect acts on the sound.
	bool					m_bRoom;
	static std::vector<CSample*> m_aAll;
	static void ApplyRoomToAll( );
	bool					m_bFilled;
	// The user data that names the sound in the OpenAL error log.
	const uintptr_t*		m_pNameData;

	static 	LTLink			m_lstSampleLoopHead;
};

LTLink CSample::m_lstSampleLoopHead;
std::vector<CSample*> CSample::m_aAll;

CSample::CSample( ) : source( sources[ 0 ] )
{
	m_b3D = false;
	m_bOverlap = false;
	m_bRoom = false;
	m_aAll.push_back( this );
	m_pNameData = m_userData;
	memset( &m_userData, 0, sizeof( m_userData ));
	memset( &m_waveFormat, 0, sizeof( m_waveFormat ));
	m_bLoopBlock = false;
	Reset( );
}

CSample::~CSample( )
{
	Term( );
	m_aAll.erase( std::find( m_aAll.begin( ), m_aAll.end( ), this ));
}

void CSample::Reset( )
{
	m_pSoundData = NULL;
	m_uiSoundDataLen = 0;
	m_bAllocatedSoundData = false;
	m_dwPlayFlags = 0;
	m_nLastPlayPos = 0;
	m_bLooping = false;
	m_bFilled = false;
	m_nLoopStart = 0;
	m_nLoopEnd = -1;
	m_bLoopBlock = false;
	sources[ 0 ] = 0;
	sources[ 1 ] = 0;
	buffer = 0;
	error = 0;
	m_fVolume = 0.0f;
	m_fPitch = 1.0f;
	m_siPan = SAMPLE_PAN_CENTER;
	alGetError();
}

void CSample::CheckAL( const char* pszCall )
{
	error = alGetError( );
	if( error != AL_NO_ERROR )
		fprintf( stderr, "OpenAL error 0x%x after %s: source %u, buffer %u, sound %s\n",
			error, pszCall, source, buffer, SoundSampleFileName( m_pNameData ));
}

void CSample::Term( )
{
	DeleteSources( );
	DeleteTails( true );
	if( buffer != 0 )
	{
		alDeleteBuffers(1, &buffer);
		CheckAL( "alDeleteBuffers" );
	}

	if( m_bAllocatedSoundData && m_pSoundData != NULL )
		delete[] m_pSoundData;

	Reset();
}

bool CSample::Init( int& hResult, void* pDS, uint32 uiNumSamples,
		bool b3DBuffer, WAVEFORMATEX* pWaveFormat, LTSOUNDFILTERDATA* pFilterData )
{
	bool bUseFilter;

	Term( );
	m_fVolume = 0.0f;

	if( pWaveFormat == NULL )
	{
		m_waveFormat.nBlockAlign = ( m_waveFormat.nChannels * m_waveFormat.wBitsPerSample ) >> 3;
		m_waveFormat.nAvgBytesPerSec = m_waveFormat.nSamplesPerSec * m_waveFormat.nBlockAlign;
	}
	else
	{
		memcpy( &m_waveFormat, pWaveFormat, sizeof( WAVEFORMATEX ) );
	}

	if (buffer == 0)
	{
		alGenBuffers(1, &buffer);
		CheckAL( "alGenBuffers" );
		if (error != AL_NO_ERROR) {
			Term();
			return false;
		}
	}

	return true;
}

bool CSample::IsPlaying( )
{
	int status;
	if( source == 0 )
		return false;

	alGetSourcei(source, AL_SOURCE_STATE, &status);
	CheckAL( "alGetSourcei" );
	if (status == AL_PLAYING)
	{
		return true;
	}
	return false;
}

// A sound that plays goes on: without the loop it plays its present turn to the end of the file.
void CSample::SetLooping( COpenALSoundSys* pSoundSys, bool bLoop )
{
	m_bLooping = bLoop;
	for( ALuint hSource : sources )
	{
		if( hSource == 0 )
			continue;
		alSourcei(hSource, AL_LOOPING, m_bLooping ? AL_TRUE : AL_FALSE);
		CheckAL( "alSourcei" );
	}
}

// The part of the buffer that repeats, in samples. OpenAL takes it only while no source holds the buffer.
void CSample::SetLoopBlock( S32 siStart, S32 siEnd, bool bEnable )
{
	if( bEnable == m_bLoopBlock && ( !bEnable || ( siStart == m_nLoopStart && siEnd == m_nLoopEnd )))
		return;
	// The end of a loop on a sound that plays: SetLooping stops the repeats, the part has no effect then.
	if( source != 0 || buffer == 0 )
		return;

	m_nLoopStart = siStart;
	m_nLoopEnd = siEnd;
	m_bLoopBlock = bEnable;

	const ALint nLength = m_waveFormat.nBlockAlign > 0 ? m_uiSoundDataLen / m_waveFormat.nBlockAlign : 0;
	const ALint nEnd = bEnable && siEnd < nLength ? ( ALint )siEnd : nLength;
	const ALint points[ 2 ] = { bEnable && siStart < nEnd ? ( ALint )siStart : 0, nEnd };
	if( nEnd <= 0 )
		return;
	alBufferiv(buffer, AL_LOOP_POINTS_SOFT, points);
	CheckAL( "alBufferiv" );
}

bool CSample::GetCurrentPosition( unsigned int* pdwPlayPos, unsigned int* pdwWritePos )
{
	if( source == 0 )
		return false;

	PRINTSTUB;
	return true;
}

// Without a source, the offset is the place where Play starts.
bool CSample::SetCurrentPosition( unsigned int dwStartOffset )
{
	if( m_waveFormat.nBlockAlign > 1 )
		dwStartOffset -= dwStartOffset % m_waveFormat.nBlockAlign;
	if( dwStartOffset >= m_uiSoundDataLen )
		dwStartOffset = 0;
	m_nLastPlayPos = dwStartOffset;

	// Both ears of a pair must keep one position, so they start again together.
	if( !m_bOverlap && IsPlaying( ))
		return Play( );

	return true;
}

// The time is that of the clock: a sound with a pitch passes more or less of its file in it.
bool CSample::SetMsPosition( S32 siMilliseconds )
{
	const double fRate = ( double )m_waveFormat.nSamplesPerSec * m_fPitch * ts_GetSoundPitch( );
	return SetCurrentPosition(( unsigned int )( siMilliseconds * fRate / 1000.0 ) * m_waveFormat.nBlockAlign );
}

bool CSample::CreateSources( )
{
	const ALsizei nWanted = IsPair( ) ? 2 : 1;
	if( source != 0 && NumSources( ) == nWanted )
		return true;

	DeleteSources( );
	alGenSources(nWanted, sources);
	CheckAL( "alGenSources" );
	if( error != AL_NO_ERROR )
	{
		sources[ 0 ] = sources[ 1 ] = 0;
		return false;
	}
	return true;
}

void CSample::DeleteSources( )
{
	if( source == 0 )
		return;

	alDeleteSources(NumSources( ), sources);
	CheckAL( "alDeleteSources" );
	sources[ 0 ] = sources[ 1 ] = 0;
}

bool CSample::Play( )
{
	if( buffer == 0 )
		return false;

	CheckAL( "an earlier OpenAL call (before Play)" );

	if( m_bOverlap )
		KeepTail( );

	if( !CreateSources( ))
		return false;

	// OpenAL refuses a new buffer on a playing or paused source.
	const ALsizei nSources = NumSources( );
	alSourceStopv(nSources, sources);
	CheckAL( "alSourceStopv" );
	for( ALsizei i = 0; i < nSources; ++i )
	{
		ALint attached = 0;
		alGetSourcei(sources[ i ], AL_BUFFER, &attached);
		CheckAL( "alGetSourcei" );
		if ((ALuint)attached != buffer)
		{
			alSourcei(sources[ i ], AL_BUFFER, buffer);
			CheckAL( "alSourcei" );
		}
		alSourcei(sources[ i ], AL_BYTE_OFFSET, m_nLastPlayPos);
		CheckAL( "alSourcei" );
		// The engine makes the volume for the distance, so OpenAL must not do it a second time.
		alSourcef(sources[ i ], AL_ROLLOFF_FACTOR, 0.0f);
		CheckAL( "alSourcef" );
		if( IsPair( ))
		{
			// One source is at the left ear and one at the right ear, so each is heard in one speaker only.
			alSourcei(sources[ i ], AL_SOURCE_RELATIVE, AL_TRUE);
			CheckAL( "alSourcei" );
			alSource3f(sources[ i ], AL_POSITION, i == 0 ? -1.0f : 1.0f, 0.0f, 0.0f);
			CheckAL( "alSource3f" );
		}
		alSourcei(sources[ i ], AL_LOOPING, m_bLooping ? AL_TRUE : AL_FALSE);
		CheckAL( "alSourcei" );
		alSourcef(sources[ i ], AL_PITCH, m_fPitch * ts_GetSoundPitch());
		CheckAL( "alSourcef" );
	}
	ApplyGain( );
	ApplyRoom( );
	alSourcePlayv(nSources, sources);
	CheckAL( "alSourcePlayv" );
	return true;
}

void CSample::ApplyRoom( )
{
#ifdef USE_EAX20_HARDWARE_FILTERS
	if( source == 0 )
		return;
	for( ALsizei i = 0; i < NumSources( ); ++i )
		s_Room.Apply( sources[ i ], m_bRoom );
#endif
}

void CSample::ApplyRoomToAll( )
{
	for( CSample* pSample : m_aAll )
		pSample->ApplyRoom( );
}

void CSample::KeepTail( )
{
	DeleteTails( false );
	if( !IsPlaying( ))
		return;

	m_aTails.insert( m_aTails.end( ), sources, sources + NumSources( ));
	sources[ 0 ] = sources[ 1 ] = 0;
}

void CSample::DeleteTails( bool bAll )
{
	for( size_t i = m_aTails.size( ); i-- > 0; )
	{
		ALint status = AL_STOPPED;
		if( !bAll )
			alGetSourcei(m_aTails[ i ], AL_SOURCE_STATE, &status);
		if( status == AL_PLAYING )
			continue;
		alDeleteSources(1, &m_aTails[ i ]);
		CheckAL( "alDeleteSources" );
		m_aTails.erase( m_aTails.begin( ) + i );
	}
}

// OpenAL holds the gain at 1 without the extension; the music can be louder than its file.
void CSample::SetSourceGain( ALuint hSource, float fGain )
{
	static const bool s_bMore = alIsExtensionPresent( "AL_SOFT_gain_clamp_ex" ) == AL_TRUE;
	if( fGain > 1.0f && s_bMore )
	{
		alSourcef(hSource, AL_MAX_GAIN, fGain);
		CheckAL( "alSourcef" );
	}
	alSourcef(hSource, AL_GAIN, fGain);
	CheckAL( "alSourcef" );
}

// The pan of DirectSound: the near ear keeps its level, the far one loses hundredths of a dB.
// The curve is that of the retail driver (SndDrv.dll 0x10007f79).
static float FarEarGain( S32 siPan )
{
	const float fSide = fabsf(( float )( siPan - SAMPLE_PAN_CENTER ));
	if( fSide <= 1.0f )
		return 1.0f;

	const float fLoss = 3333.333f * powf(( 1.0f - 1.0f / fSide ) * ( 64.0f / 63.0f ), 48.0f );
	return powf( 10.0f, -floorf( fLoss ) / 2000.0f );
}

void CSample::ApplyGain( )
{
	if( source == 0 )
		return;

	for( ALsizei i = 0; i < NumSources( ); ++i )
	{
		const bool bFar = i == 0 ? m_siPan > SAMPLE_PAN_CENTER : m_siPan < SAMPLE_PAN_CENTER;
		SetSourceGain( sources[ i ], m_fVolume * ( IsPair( ) && bFar ? FarEarGain( m_siPan ) : 1.0f ));
	}
}

void CSample::SetVolume( float fVolume )
{
	m_fVolume = fVolume;
	ApplyGain( );
	for( ALuint hSource : m_aTails )
		SetSourceGain( hSource, m_fVolume );
}

void CSample::SetGain( float fGain )
{
	SetVolume( m_fVolume * fGain );
}

void CSample::SetPan( S32 siPan )
{
	m_siPan = siPan;
	ApplyGain( );
}

bool CSample::Stop( bool bReset )
{
	DeleteTails( true );
	if( source == 0 )
		return false;

	// A stopped source has the offset 0, so read the offset first.
	if( bReset )
		m_nLastPlayPos = 0;
	else if( IsPlaying( ))
	{
		alGetSourcei(source, AL_BYTE_OFFSET, &m_nLastPlayPos);
		CheckAL( "alGetSourcei" );
	}

	alSourceStopv(NumSources( ), sources);
	CheckAL( "alSourceStopv" );
	if (! m_bLooping )
		DeleteSources( );
	return true;
}

void CSample::Restore( )
{
	// OpenAL buffers are never lost, unlike DirectSound buffers.
	if( buffer == 0 || m_bFilled )
		return;

	Fill( );
}

bool CSample::Fill( )
{
	ALenum fmt;
	if( m_pSoundData == NULL)
	{
		printf("Error in Fill - data is null!\n");
		return false;
	}
	if( m_uiSoundDataLen == 0)
	{
		printf("Error in Fill - m_uiSoundDataLen is zero!\n");
		return false;
	}
	if(buffer == 0 )
	{
		printf("Error in Fill - buffer is zero!\n");
		return false;
	}

	// Make sure we're stopped.  Shouldn't get here, since buffer's are stopped
	// when the sound ends.
	if( IsPlaying( ))
		fprintf( stderr, "CSample::Fill: source %u still plays, sound %s\n", source, SoundSampleFileName( m_pNameData ));

	if (m_waveFormat.nChannels != 1 && m_waveFormat.nChannels != 2)
	{
		ASSERT(!"CSample::Fill: Invalid number of channels.");
	}

	switch (m_waveFormat.wBitsPerSample)
	{
	case 8:
		fmt = m_waveFormat.nChannels == 2 ? AL_FORMAT_STEREO8 : AL_FORMAT_MONO8;
		break;
	case 16:
		fmt = m_waveFormat.nChannels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16;
		break;
	default:
		printf("Error in %s:%i: bps is invalid, got %i!\n", __FILE__, __LINE__, m_waveFormat.wBitsPerSample);
		return false;
	}

	// OpenAL refuses new data in a buffer that a source holds, even a stopped source.
	DeleteSources( );

	alBufferData(buffer, fmt, m_pSoundData, m_uiSoundDataLen, m_waveFormat.nSamplesPerSec);
	CheckAL( "alBufferData" );
	if (error != AL_NO_ERROR)
		return false;
	m_bFilled = true;

	return true;
}

//! I3DObject

class I3DObject
{
public:
	I3DObject( );
	virtual ~I3DObject( );
	void Reset( );
	bool Init( );
	void Term( );
	virtual void SetPosition( LTVector& pos );
	virtual void SetVelocity( LTVector& vel );
	virtual void SetOrientation( LTVector& up, LTVector& face );

public:
	LTVector	m_position;
	LTVector	m_velocity;
	LTVector	m_up;
	LTVector	m_face;
	uintptr_t			m_userData[ MAX_USER_DATA_INDEX + 1 ];
};

I3DObject::I3DObject( )
{
	Reset( );
	memset( &m_userData, 0, sizeof( m_userData ));
}

I3DObject::~I3DObject( )
{
	Term( );
}

void I3DObject::Reset( )
{
	m_position = LTVector( 0.0f, 0.0f, 0.0f );
	m_velocity = LTVector( 0.0f, 0.0f, 0.0f );
	m_up = LTVector( 0.0f, 0.0f, 0.0f );
	m_face = LTVector( 0.0f, 0.0f, 0.0f );
//	for( S32 i = 0; i < MAX_USER_DATA_INDEX + 1; m_userData[ i++ ] = 0 );
}

bool I3DObject::Init( )
{
	Term( );
	return true;
}

void I3DObject::Term( )
{
	Reset( );
}

void I3DObject::SetPosition( LTVector& pos )
{
	m_position = pos;
}

void I3DObject::SetVelocity( LTVector& vel )
{
	m_velocity = vel;
}

void I3DObject::SetOrientation( LTVector& up, LTVector& face )
{
	m_up = up;
	m_face = face;
}

//! C3DSample

class C3DSample : public I3DObject
{
public:
	C3DSample( );
	virtual ~C3DSample( );
	void Reset( );
	bool Init( int& hResult, void* pDS, uint32 uiNumSamples, WAVEFORMATEX* pWaveFormat, LTSOUNDFILTERDATA* pFilterData );

	void Term( );
	virtual void SetPosition( LTVector& pos );
	virtual void SetVelocity( LTVector& vel );
	virtual void SetOrientation( LTVector& up, LTVector& face );
public:
	U32						m_status;
	CSample					m_sample;

	void Play( );
	void ApplySourceState( );
};

C3DSample::C3DSample( )
{
	Reset( );
	m_sample.m_b3D = true;
	m_sample.m_pNameData = m_userData;
}

C3DSample::~C3DSample( )
{
	Term( );
}

void C3DSample::Reset( )
{
	I3DObject::Reset( );
	m_sample.Reset( );
	m_status = LS_DONE;
}

// A new source has no place and no speed.
void C3DSample::Play( )
{
	if( !m_sample.CreateSources( ))
		return;
	ApplySourceState( );
	m_sample.Play( );
}

void C3DSample::ApplySourceState( )
{
	if( m_sample.source == 0 )
		return;

	alSource3f(m_sample.source, AL_POSITION, -m_position.x, m_position.y, m_position.z);
	m_sample.CheckAL( "alSource3f" );
	alSource3f(m_sample.source, AL_VELOCITY, -m_velocity.x, m_velocity.y, m_velocity.z);
	m_sample.CheckAL( "alSource3f" );
}

bool C3DSample::Init( int& hResult, void* pDS, uint32 uiNumSamples, WAVEFORMATEX* pWaveFormat, LTSOUNDFILTERDATA* pFilterData )
{
	Term( );

	if( !I3DObject::Init( ) )
	{
		return false;
	}

	return m_sample.Init( hResult, pDS, uiNumSamples, true, pWaveFormat, pFilterData );
}

void C3DSample::Term( )
{
	m_sample.Term( );
	I3DObject::Term( );

	Reset( );
}

void C3DSample::SetPosition( LTVector& pos )
{
	I3DObject::SetPosition(	pos );
	ApplySourceState( );
}

void C3DSample::SetVelocity( LTVector& vel )
{
	I3DObject::SetVelocity( vel );
	ApplySourceState( );
}

void C3DSample::SetOrientation( LTVector& up, LTVector& face )
{
	I3DObject::SetOrientation( up, face );
	PRINTSTUB;
}

//! C3DListener

class C3DListener : public I3DObject
{
public:
	virtual void SetPosition( LTVector& pos );
	virtual void SetVelocity( LTVector& vel );
	virtual void SetOrientation( LTVector& up, LTVector& face );
};

// OpenAL has right-handed axes, so the sources and the ears negate x.
void C3DListener::SetPosition( LTVector& pos )
{
	I3DObject::SetPosition( pos );
	alListener3f(AL_POSITION, -pos.x, pos.y, pos.z);
	CheckALListener( "alListener3f" );
}

void C3DListener::SetVelocity( LTVector& vel )
{
	I3DObject::SetVelocity( vel );
	alListener3f(AL_VELOCITY, -vel.x, vel.y, vel.z);
	CheckALListener( "alListener3f" );
}

void C3DListener::SetOrientation( LTVector& up, LTVector& face )
{
	I3DObject::SetOrientation( up, face );
	const ALfloat ori[6] = { -face.x, face.y, face.z, -up.x, up.y, up.z };
	alListenerfv(AL_ORIENTATION, ori);
	CheckALListener( "alListenerfv" );
}

#define STR_BUFFER_SIZE			8192

class WaveFile
{
public:
    WaveFile (void);
    ~WaveFile (void);
	void Clear(void);
    bool Open (char* pszFilename, uint32 nFilePos);
	void Close(void);
    bool Cue (void);
	bool IsMP3() { return m_bMP3Compressed; }
    unsigned int Read (unsigned char * pbDest, unsigned int cbSize);
	unsigned int ReadCompressed( unsigned char* pbDest, unsigned int cbSize, unsigned char* pCompressedBuffer, unsigned char* pbDecompressedBuffer );
    unsigned int GetAvgDataRate (void) { return (m_nAvgDataRate); }
    unsigned int GetDataSize (void) { return (m_nDataSize); }
    unsigned int GetNumBytesRead (void) { return (m_nBytesRead); }
	unsigned int GetNumBytesCopied( ) { return m_nBytesCopied; }
	unsigned int GetMaxBytesRead( ) { return m_nMaxBytesRead; }
	unsigned int GetMaxBytesCopied( ) { return m_nMaxBytesCopied; }
    unsigned int GetDuration (void) { return (m_nDuration); }
    unsigned char GetSilenceData (void);
	void SetBytesPerSample( unsigned int nBytesPerSample ) { m_nBytesPerSample = nBytesPerSample; }

	unsigned int SeekFromStart( uint32 nBytes );
	unsigned int SeekFromStartCompressed( uint32 nBytes );

	// Integration functions
	bool IsActive()	{ return (m_hStream) ? true : false;  }
	void SetStream(LHSTREAM hStream) { m_hStream = hStream; }
	LHSTREAM GetStream() { return m_hStream;  }

	// decompression related functions
	void SetSrcBufferSize( unsigned long ulSrcBufferSize ) { m_ulSrcBufferSize = ulSrcBufferSize; }

    WAVEFORMATEX m_wfmt;

protected:
	uint32 m_nFilePos;			// Offset from the beginning of the file where the wav is.
	unsigned int m_nDuration;           // duration of sound in msec
	unsigned int m_nBlockAlign;         // wave data block alignment spec
	unsigned int m_nAvgDataRate;        // average wave data rate
	unsigned int m_nDataSize;           // size of data chunk
	unsigned int m_nBytesRead;			// Number of uncompressed bytes read.
	unsigned int m_nMaxBytesRead;		// Maximum number of bytes read, regardless of looping back.
	unsigned int m_nBytesCopied;		// Number of uncompressed bytes copied.
	unsigned int m_nMaxBytesCopied;		// Maximum number of bytes copied, regardless of looping back.
	unsigned int m_nBytesPerSample;		// number of bytes in each sample


	// Integration data
	LHSTREAM m_hStream;

	// for files that need to be decompressed
	bool m_bMP3Compressed;
	unsigned long m_ulSrcBufferSize;
	unsigned int m_nRemainderBytes;
	unsigned int m_nRemainderOffset;
	unsigned char m_RemainderBuffer[STR_BUFFER_SIZE];
};

// WaveFile class implementation
//
////////////////////////////////////////////////////////////


// Constructor
WaveFile::WaveFile (void)
{
	Clear();
}

// Destructor
WaveFile::~WaveFile (void)
{
	Close();
}


void WaveFile::Clear()
{
    // Init data members
    m_nBlockAlign= 0;
    m_nAvgDataRate = 0;
    m_nDataSize = 0;
    m_nBytesRead = 0;
	m_nMaxBytesRead = 0;
    m_nBytesCopied = 0;
	m_nMaxBytesCopied = 0;
    m_nDuration = 0;
	m_nBytesPerSample = 0;
	m_hStream = NULL;
	m_bMP3Compressed = false;
	m_ulSrcBufferSize = 0;
	m_nRemainderBytes = 0;
	m_nRemainderOffset = 0;
}


void WaveFile::Close()
{
	m_hStream = NULL;

	Clear( );
}

// Open
bool WaveFile::Open (char* pszFilename, uint32 nFilePos)
{
    return false;
}

// Cue
//
bool WaveFile::Cue (void)
{
   return true;
}

unsigned int WaveFile::Read (unsigned char* pbDest, unsigned int cbSize)
{
    return 0;
}

unsigned int WaveFile::SeekFromStart( uint32 nBytes )
{
	if( !Cue( ))
		return 0;

	return Read( NULL, nBytes );
}

unsigned int WaveFile::ReadCompressed( unsigned char* pbDest, unsigned int cbSize, unsigned char* pCompressedBuffer, unsigned char* pDecompressedBuffer )
{
	return 0;
}


unsigned int WaveFile::SeekFromStartCompressed( uint32 nBytes )
{
	return 0;
}


unsigned char WaveFile::GetSilenceData (void)
{
    return 0;
}

//! CStream

class CStream : public CSample
{
public:
	CStream( CStream* pPrev, CStream* pNext );
	virtual ~CStream( );
	void HandleUpdate( COpenALSoundSys* pSoundSys );
	uint32 FillBuffer( COpenALSoundSys* pSoundSys );

	void ReadStreamIntoBuffer( COpenALSoundSys* pSoundSys, unsigned char* pBuffer, int32 nBufferSize );

public:
	streamBufferParams_t m_streamBufferParams;
	uint32		m_uiNextWriteOffset;
	uint32		m_uiBufferSize;
	CStream*	m_pPrev;
	CStream*	m_pNext;
	WaveFile*   m_pWaveFile;
	int8		m_nEventNum;
};

CStream::CStream( CStream* pPrev, CStream* pNext ) :
	CSample( ), m_pPrev( pPrev ), m_pNext( pNext )
{
	if( m_pPrev != NULL )
	{
		m_pNext = m_pPrev->m_pNext;
		m_pPrev->m_pNext = this;
	}

	if( m_pNext != NULL )
	{
		m_pPrev = m_pNext->m_pPrev;
		m_pNext->m_pPrev = this;
	}

	m_uiBufferSize = 0;
	m_uiNextWriteOffset = 0;
	m_pWaveFile = NULL;
	m_nEventNum = -1;
}

CStream::~CStream( )
{
	if( m_pPrev != NULL )
		m_pPrev->m_pNext = m_pNext;

	if( m_pNext != NULL )
		m_pNext->m_pPrev = m_pPrev;
}


void CStream::ReadStreamIntoBuffer( COpenALSoundSys* pSoundSys, unsigned char* pBuffer, int32 nBufferSize )
{
	PRINTSTUB;
}


// stream in more data when we get an
// update event
void CStream::HandleUpdate( COpenALSoundSys* pSoundSys )
{
	//TODO: Maybe use mpg123
	PRINTSTUB;
}


// fills in stream at current update location
uint32 CStream::FillBuffer( COpenALSoundSys* pSoundSys )
{
    ALenum fmt;
	if( m_pSoundData == NULL)
	{
		printf("Error in Fill - data is null!\n");
		return false;
	}
	if( m_uiSoundDataLen == 0)
	{
		printf("Error in Fill - m_uiSoundDataLen is zero!\n");
		return false;
	}
	if(buffer == 0 )
	{
		printf("Error in Fill - buffer is zero!\n");
		return false;
	}

	// Make sure we're stopped.  Shouldn't get here, since buffer's are stopped
	// when the sound ends.
	if( IsPlaying( ))
	{
		ASSERT( !"CSample::Fill:  Buffer should have been stopped before reaching fill." );
	}

	if (m_waveFormat.nChannels != 1 && m_waveFormat.nChannels != 2)
	{
		ASSERT(!"CStream::FillBuffer: Invalid number of channels.");
	}

	switch (m_pWaveFile->m_wfmt.wBitsPerSample)
	{
	case 8:
		fmt = m_waveFormat.nChannels == 2 ? AL_FORMAT_STEREO8 : AL_FORMAT_MONO8;
		break;
	case 16:
		fmt = m_waveFormat.nChannels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16;
		break;
	default:
		printf("Error in %s:%i: bps is invalid, got %i!\n", __FILE__, __LINE__, m_waveFormat.wBitsPerSample);
		return false;
	}

	alBufferData(buffer, fmt, m_pSoundData, m_uiSoundDataLen, m_waveFormat.nSamplesPerSec);
	CheckAL( "alBufferData" );

	return 1;
}



//! COpenALSoundSys

class COpenALSoundSys : public ILTSoundSys
{
    char error[1024];
public:
	COpenALSoundSys( ) {
        memset(error, 0, sizeof(error));
        strncpy(error, "no error", sizeof(error));
        alcontext = NULL;
        aldevice = NULL;
    }
	virtual ~COpenALSoundSys( ) {}

public:
	virtual bool		Init( );
	virtual void		Term( );

public:
	virtual void*		GetDDInterface( uint uiDDInterfaceId );

public:
	// system wide functions
	virtual void		Lock( void );
	virtual void		Unlock( void );
	virtual S32			Startup( void );
	virtual void		Shutdown( void );
	virtual U32			MsCount( void );
	virtual S32			SetPreference( U32 uiNumber, S32 siValue );
	virtual S32			GetPreference( U32 uiNumber );
	virtual void		MemFreeLock( void* ptr );
	virtual void*		MemAllocLock( U32 uiSize );
	virtual char*	    LastError( void );

	// digital sound driver functions
	virtual S32			WaveOutOpen( LHDIGDRIVER* phDriver, PHWAVEOUT* pphWaveOut,
		S32 siDeviceId, void* pWaveFormat );
	virtual void		WaveOutClose( LHDIGDRIVER hDriver );
	virtual void		SetDigitalMasterVolume( LHDIGDRIVER hDig, S32 siMasterVolume );
	virtual S32			GetDigitalMasterVolume( LHDIGDRIVER hDig );
	virtual S32			DigitalHandleRelease( LHDIGDRIVER hDriver );
	virtual S32			DigitalHandleReacquire( LHDIGDRIVER hDriver );
#ifdef USE_EAX20_HARDWARE_FILTERS
	virtual bool		SetEAX20Filter(bool bEnable, LTSOUNDFILTERDATA* pFilterData);
	// The sound manager would play the sounds from around on 3d samples; here the effect acts on each kind of sample.
	virtual bool		SupportsEAX20Filter() { return false; }
	// SetEAX20Filter does it for all samples.
	virtual bool		SetEAX20BufferSettings(LHSAMPLE hSample, LTSOUNDFILTERDATA* pFilterData) { return true; }
#endif

	// 3d sound provider functions
    virtual void        Set3DProviderMinBuffers(uint32 uiMinBuffers){};
	virtual sint32      Open3DProvider( LHPROVIDER hLib );
	virtual void		Close3DProvider( LHPROVIDER hLib );
	virtual void		Set3DProviderPreference( LHPROVIDER hLib, char* sName, void* pVal );
	virtual void		Get3DProviderAttribute( LHPROVIDER hLib, char* sName, void* pVal );
	virtual S32			Enumerate3DProviders( LHPROENUM* phNext, LHPROVIDER* phDest, const char** psName);
	virtual S32			Get3DRoomType( LHPROVIDER hLib );
	virtual void		Set3DRoomType( LHPROVIDER hLib, S32 siRoomType );

	// 3d listener functions
	virtual LH3DPOBJECT	Open3DListener( LHPROVIDER hLib );
	virtual void		Close3DListener( LH3DPOBJECT hListener );
	virtual void		SetListenerDoppler( LH3DPOBJECT hListener, float fDoppler );
	virtual void		CommitDeferred() {};

	// 3d sound object functions
	virtual void		Set3DPosition( LH3DPOBJECT hObj, float fX, float fY, float fZ);
	virtual void		Set3DVelocityVector( LH3DPOBJECT hObj, float fDX_per_ms, float fDY_per_ms, float fDZ_per_ms );
	virtual void		Set3DOrientation( LH3DPOBJECT hObj, float fX_face, float fY_face, float fZ_face, float fX_up, float fY_up, float fZ_up );
	virtual void		Set3DUserData( LH3DPOBJECT hObj, U32 uiIndex, uintptr_t siValue );
	virtual void		Get3DPosition( LH3DPOBJECT hObj, float* pfX, float* pfY, float* pfZ);
	virtual void		Get3DVelocity( LH3DPOBJECT hObj, float* pfDX_per_ms, float* pfDY_per_ms, float* pfDZ_per_ms );
	virtual void		Get3DOrientation( LH3DPOBJECT hObj, float* pfX_face, float* pfY_face, float* pfZ_face, float* pfX_up, float* pfY_up, float* pfZ_up );
	virtual uintptr_t			Get3DUserData( LH3DPOBJECT hObj, U32 uiIndex);

	// 3d sound sample functions
	virtual LH3DSAMPLE	Allocate3DSampleHandle( LHPROVIDER hLib );
	virtual void		Release3DSampleHandle( LH3DSAMPLE hS );
	virtual void		Stop3DSample( LH3DSAMPLE hS );
	virtual void		Start3DSample( LH3DSAMPLE hS );
	virtual void		Resume3DSample( LH3DSAMPLE hS );
	virtual void		End3DSample( LH3DSAMPLE hS );
	virtual sint32		Init3DSampleFromAddress( LH3DSAMPLE hS, void* pStart,
		uint32 uiLen, void* pWaveFormat, sint32 siPlaybackRate, LTSOUNDFILTERDATA* pFilterData  );
	virtual sint32		Init3DSampleFromFile( LH3DSAMPLE hS, void* pFile_image,
		sint32 siBlock, sint32 siPlaybackRate, LTSOUNDFILTERDATA* pFilterData );
	virtual sint32		Get3DSampleVolume( LH3DSAMPLE hS ) {return 0;};
	virtual void		Set3DSampleVolume( LH3DSAMPLE hS, S32 siVolume );
	virtual U32			Get3DSampleStatus( LH3DSAMPLE hS );
	virtual void		Set3DSampleMsPosition( LHSAMPLE hS, sint32 siMilliseconds );
	virtual S32			Set3DSampleInfo( LH3DSAMPLE hS, LTSOUNDINFO* pInfo );
	virtual void		Set3DSamplePlaybackRate( LH3DSAMPLE hS, S32 siPlayback_rate );
	virtual void		Set3DSampleDistances( LH3DSAMPLE hS, float fMax_dist, float fMin_dist );
	virtual void		Set3DSamplePreference( LH3DSAMPLE hSample, char* sName, void* pVal );
	virtual void		Set3DSampleLoopBlock( LH3DSAMPLE hS, sint32 siLoop_start_offset, sint32 siLoop_end_offset, bool bEnable );
	virtual void		Set3DSampleLoop( LH3DSAMPLE hS, bool bLoop );
	virtual void		Set3DSampleObstruction( LH3DSAMPLE hS, float fObstruction );
	virtual float		Get3DSampleObstruction( LH3DSAMPLE hS );
	virtual void		Set3DSampleOcclusion( LH3DSAMPLE hS, float fOcclusion );
	virtual float		Get3DSampleOcclusion( LH3DSAMPLE hS );

	// 2d sound sample functions
	virtual LHSAMPLE	AllocateSampleHandle( LHDIGDRIVER hDig );
	virtual void		ReleaseSampleHandle( LHSAMPLE hS );
	virtual void		InitSample( LHSAMPLE hS );
	virtual sint32		InitSampleFromAddress( LHSAMPLE hS, void* pStart, uint32 uiLen, void* pWaveFormat, sint32 siPlaybackRate, LTSOUNDFILTERDATA* pFilterData );
	virtual sint32		InitSampleFromFile( LHSAMPLE hS, void* pFile_image, sint32 siBlock, sint32 siPlaybackRate, LTSOUNDFILTERDATA* pFilterData );
	virtual void		StopSample( LHSAMPLE hS );
	virtual void		StartSample( LHSAMPLE hS );
	virtual void		ResumeSample( LHSAMPLE hS );
	virtual void		EndSample( LHSAMPLE hS );
	virtual void		SetSampleVolume( LHSAMPLE hS, S32 siVolume );
	virtual void		SetSampleGain( LHSAMPLE hS, float fGain );
	virtual void		SetSampleOverlap( LHSAMPLE hS, bool bOverlap );
	virtual void		SetSampleRoom( LHSAMPLE hS, bool bRoom );
	virtual void		Set3DSampleRoom( LH3DSAMPLE hS, bool bRoom );
	virtual void		SetSamplePan( LHSAMPLE hS, S32 siPan );
	virtual sint32		GetSampleVolume( LHSAMPLE hS );
	virtual sint32		GetSamplePan( LHSAMPLE hS );
	virtual void		SetSampleUserData( LHSAMPLE hS, U32 uiIndex, uintptr_t siValue );
	virtual void		GetDirectSoundInfo( LHSAMPLE hS, PTDIRECTSOUND* ppDS, PTDIRECTSOUNDBUFFER* ppDSB );
	virtual void		SetSampleType( LHSAMPLE hS, S32 siFormat, U32 uiFlags );
	virtual void		SetSampleReverb( LHSAMPLE hS, float fReverb_level, float fReverb_reflect_time, float fReverb_decay_time );
	virtual void		SetSampleAddress( LHSAMPLE hS, void* pStart, U32 uiLen );
	virtual sint32		SetSampleFile( LHSAMPLE hS, void* pFile_image, S32 siBlock );
	virtual void		SetSamplePlaybackRate( LHSAMPLE hS, S32 siPlayback_rate );
	virtual void		SetSampleLoopBlock( LHSAMPLE hS, S32 siLoop_start_offset, S32 siLoop_end_offset, bool bEnable);
	virtual void		SetSampleLoop( LHSAMPLE hS, bool bLoop );
	virtual void		SetSampleMsPosition( LHSAMPLE hS, S32 siMilliseconds );
	virtual uintptr_t		GetSampleUserData( LHSAMPLE hS, U32 uiIndex );
	virtual uint32		GetSampleStatus( LHSAMPLE hS );

	// old 2d sound stream functions
	virtual LHSTREAM	OpenStream( char* sFilename, uint32 nOffset, LHDIGDRIVER hDig, char* sStream, S32 siStream_mem );
	virtual void		SetStreamLoop( LHSTREAM hStream, bool bLoop );
	virtual void		SetStreamPlaybackRate( LHSTREAM hStream, S32 siRate );
	virtual void		SetStreamMsPosition( LHSTREAM hS, S32 siMilliseconds );
	virtual void		SetStreamUserData( LHSTREAM hS, U32 uiIndex, S32 siValue);
	virtual S32			GetStreamUserData( LHSTREAM hS, U32 uiIndex);

	// new 2d sound stream functions
	virtual void		CloseStream( LHSTREAM hStream );
	virtual void		StartStream( LHSTREAM hStream );
	virtual void		PauseStream( LHSTREAM hStream, sint32 siOnOff );
	virtual void		ResetStream( LHSTREAM hStream );
	virtual void		SetStreamVolume( LHSTREAM hStream, sint32 siVolume );
	virtual void		SetStreamPan( LHSTREAM hStream, sint32 siPan );
	virtual sint32		GetStreamVolume( LHSTREAM hStream );
	virtual sint32		GetStreamPan( LHSTREAM hStream );
	virtual uint32		GetStreamStatus( LHSTREAM hStream );
	virtual sint32		GetStreamBufferParam( LHSTREAM hStream, uint32 uiParam );
	virtual void		ClearStreamBuffer( LHSTREAM hStream, bool bClearStreamDataQueue = true);
	virtual bool		QueueStreamData( LHSTREAM, uint8* pucPCMSoundData, uint uiNumBytes );
	virtual	sint32		GetStreamDataQueueSize( LHSTREAM hStream );

	// wave file decompression functons
	virtual S32			DecompressADPCM( LTSOUNDINFO* pInfo, void** ppOutData, U32* puiOutSize );
	virtual S32			DecompressASI( void* pInData, U32 uiInSize, char* sFilename_ext, void** ppWav, U32* puiWavSize, LTLENGTHYCB fnCallback );

	// Gets the ticks spent in sound thread.
	virtual uint32		GetThreadedSoundTicks( ) {return 0;};

	virtual bool		HasOnBoardMemory( ){return false;};

public:
	bool SetSampleNotify( CSample* pSample, bool bEnable );
	static COpenALSoundSys m_OpenALSoundSys;
	static const char*	m_pCOpenALSoundSysDesc;
	WAVEFORMATEX		sys_waveFormat;
	ALCdevice* aldevice;
	ALCcontext* alcontext;
	int m_hResult;
	WaveFile			m_WaveStream[MAX_WAVE_STREAMS];
	CStream*			m_pStreams;
	C3DListener			m_Listener;
};

bool COpenALSoundSys::Init( )
{
	LT_MEM_TRACK_ALLOC(m_pStreams = new CStream( NULL, NULL ),LT_MEM_TYPE_SOUND);
	return true;
}

void COpenALSoundSys::Term( )
{
}

void* COpenALSoundSys::GetDDInterface( uint uiDDInterfaceId )
{
	return NULL;
}

// system wide functions
void COpenALSoundSys::Lock( void )
{
}

void COpenALSoundSys::Unlock( void )
{
}

S32	COpenALSoundSys::Startup( void )
{
	int mpg_error;
	if (alcontext != NULL)
	{
		return 0;
	}

	aldevice = alcOpenDevice(0);
	if (aldevice == NULL)
		fprintf(stderr, "sound: alcOpenDevice failed\n");
	else
	{
		alcontext = alcCreateContext(aldevice, 0);
		if (alcontext == NULL)
		{
			fprintf(stderr, "sound: alcCreateContext failed: 0x%x\n", alcGetError(aldevice));
			alcCloseDevice(aldevice);
			aldevice = NULL;
		}
		else
		{
			alcMakeContextCurrent(alcontext);
#ifdef USE_EAX20_HARDWARE_FILTERS
			s_Room.Init( aldevice );
#endif
		}
	}

	mpg_error = mpg123_init();

	if (mpg_error != MPG123_OK)
	{
		printf("Couldn't init MPG123!\n");
	}

	return 0;
}

void COpenALSoundSys::Shutdown( void )
{
#ifdef USE_EAX20_HARDWARE_FILTERS
	s_Room.Term( );
#endif
	alcMakeContextCurrent(0);
	if (alcontext)
	{
		alcDestroyContext(alcontext);
		alcontext = NULL;
	}
	if (aldevice)
	{
		alcCloseDevice(aldevice);
		aldevice = NULL;
	}

	while( m_pStreams != NULL )
	{
		CStream* pStream = m_pStreams;
		m_pStreams = m_pStreams->m_pNext;
		delete pStream;
	}

	mpg123_exit();
}

U32	COpenALSoundSys::MsCount( void )
{
	return SDL_GetTicks();
}

S32	COpenALSoundSys::SetPreference( U32 uiNumber, S32 siValue )
{
	return 0;
}

S32	COpenALSoundSys::GetPreference( U32 uiNumber )
{
	return 0;
}

void COpenALSoundSys::MemFreeLock( void* ptr )
{
	LTMemFree( ptr );
}

void* COpenALSoundSys::MemAllocLock( U32 uiSize )
{
	void* p;
	LT_MEM_TRACK_ALLOC(p = LTMemAlloc( uiSize ),LT_MEM_TYPE_SOUND);
	return p;
}

char* COpenALSoundSys::LastError( void )
{
	return error;
}

// digital sound driver functions
S32	COpenALSoundSys::WaveOutOpen( LHDIGDRIVER* phDriver, PHWAVEOUT* pphWaveOut,
	S32 siDeviceId, void* pWaveFormat )
{
	*phDriver = alcontext;
	return alcontext ? LS_OK : LS_ERROR;
}

void COpenALSoundSys::WaveOutClose( LHDIGDRIVER hDriver )
{
}

#define DSBVOLUME_MIN -10000

#define MAX_MASTER_VOLUME	127
#define MIN_MASTER_VOLUME	1

void COpenALSoundSys::SetDigitalMasterVolume( LHDIGDRIVER hDig, S32 siMasterVolume )
{
}

S32	COpenALSoundSys::GetDigitalMasterVolume( LHDIGDRIVER hDig )
{
	return 0;
}

S32	COpenALSoundSys::DigitalHandleRelease( LHDIGDRIVER hDriver )
{
	return 0;
}

S32	COpenALSoundSys::DigitalHandleReacquire( LHDIGDRIVER hDriver )
{
	return 0;
}

// 3d sound provider functions
sint32 COpenALSoundSys::Open3DProvider( LHPROVIDER hLib )
{
	return LTTRUE;
}

void COpenALSoundSys::Close3DProvider( LHPROVIDER hLib )
{
}

void COpenALSoundSys::Set3DProviderPreference( LHPROVIDER hLib, char* sName, void* pVal )
{
}

void COpenALSoundSys::Get3DProviderAttribute( LHPROVIDER hLib, char* sName, void* pVal )
{
	int *pnVal = (int*) pVal;
    if (strcmp(sName, "Max samples") == 0)
	{
		*pnVal =  64;
	}
}

S32	COpenALSoundSys::Enumerate3DProviders( LHPROENUM* phNext, LHPROVIDER* phDest, const char** psName)
{
	int nCur = *phNext;
	phNext[0] += 1;

	if (nCur == NUM_PROVIDERS)
	{
		*psName = NULL;
		*phDest = 0;
		return 0;
	}

	switch (nCur)
	{
		case 0:
			//done to make CGameClientShell::InitSound happy and make CSoundMgr
			//think we have a 3D sound provider
			*psName = "DirectSound Hardware";
			*phDest = 1;
		break;
	}

	return 1;
}

S32	COpenALSoundSys::Get3DRoomType( LHPROVIDER hLib )
{
	return 0;
}

void COpenALSoundSys::Set3DRoomType( LHPROVIDER hLib, S32 siRoomType )
{
}

// 3d listener functions
LH3DPOBJECT	COpenALSoundSys::Open3DListener( LHPROVIDER hLib )
{
	return alcontext ? &m_Listener : NULL;
}

// The limits are those of the retail driver (SndDrv.dll 0x100063a0).
void COpenALSoundSys::SetListenerDoppler( LH3DPOBJECT hListener, float fDoppler )
{
	alDopplerFactor(fDoppler < 0.0f ? 0.0f : ( fDoppler > 10.0f ? 10.0f : fDoppler ));
	CheckALListener( "alDopplerFactor" );
}

void COpenALSoundSys::Close3DListener( LH3DPOBJECT hListener )
{
}

// 3d sound object functions
void COpenALSoundSys::Set3DPosition( LH3DPOBJECT hObj, float fX, float fY, float fZ)
{
	if( hObj == NULL )
		return;

	LTVector pos{fX,fY,fZ};
	(( I3DObject* )hObj )->SetPosition( pos );
}

void COpenALSoundSys::Set3DVelocityVector( LH3DPOBJECT hObj, float fDX_per_s, float fDY_per_s, float fDZ_per_s )
{
	if( hObj == NULL )
		return;

	LTVector vel{fDX_per_s,fDY_per_s,fDZ_per_s};
	(( I3DObject* )hObj )->SetVelocity( vel );
}

void COpenALSoundSys::Set3DOrientation( LH3DPOBJECT hObj, float fX_face, float fY_face, float fZ_face, float fX_up, float fY_up, float fZ_up )
{
	if( hObj == NULL )
		return;

	LTVector up{fX_up,fY_up,fZ_up}, face{fX_face,fY_face,fZ_face};
	(( I3DObject* )hObj )->SetOrientation( up, face );
}

void COpenALSoundSys::Set3DUserData( LH3DPOBJECT hObj, U32 uiIndex, uintptr_t siValue )
{
	if( hObj == NULL || uiIndex > MAX_USER_DATA_INDEX )
		return;

	I3DObject* p3DObject = ( I3DObject* )hObj;
	p3DObject->m_userData[ uiIndex ] = siValue;
}

void COpenALSoundSys::Get3DPosition( LH3DPOBJECT hObj, float* pfX, float* pfY, float* pfZ)
{
	if( hObj == NULL )
		return;

	const LTVector& pos = (( I3DObject* )hObj )->m_position;
	*pfX = pos.x; *pfY = pos.y; *pfZ = pos.z;
}

void COpenALSoundSys::Get3DVelocity( LH3DPOBJECT hObj, float* pfDX_per_ms, float* pfDY_per_ms, float* pfDZ_per_ms )
{
	if( hObj == NULL )
		return;

	const LTVector& vel = (( I3DObject* )hObj )->m_velocity;
	*pfDX_per_ms = vel.x; *pfDY_per_ms = vel.y; *pfDZ_per_ms = vel.z;
}

void COpenALSoundSys::Get3DOrientation( LH3DPOBJECT hObj, float* pfX_face, float* pfY_face, float* pfZ_face, float* pfX_up, float* pfY_up, float* pfZ_up )
{
	if( hObj == NULL )
		return;

	const I3DObject* p3DObject = ( const I3DObject* )hObj;
	*pfX_face = p3DObject->m_face.x; *pfY_face = p3DObject->m_face.y; *pfZ_face = p3DObject->m_face.z;
	*pfX_up = p3DObject->m_up.x; *pfY_up = p3DObject->m_up.y; *pfZ_up = p3DObject->m_up.z;
}

uintptr_t	COpenALSoundSys::Get3DUserData( LH3DPOBJECT hObj, U32 uiIndex)
{
	if( hObj == NULL || uiIndex > MAX_USER_DATA_INDEX )
		return 0;

	I3DObject* p3DObject = ( I3DObject* )hObj;
	return p3DObject->m_userData[ uiIndex ];
}

// 3d sound sample functions
LH3DSAMPLE COpenALSoundSys::Allocate3DSampleHandle( LHPROVIDER hLib )
{
	C3DSample* p3DSample;
	LT_MEM_TRACK_ALLOC(p3DSample = new C3DSample,LT_MEM_TYPE_SOUND);

	// 3d sounds must be mono
	CSample* pSample = &p3DSample->m_sample;
	pSample->m_waveFormat.nChannels = 1;

    // Create buffer.
	p3DSample->Init( m_hResult, NULL, 44100, &pSample->m_waveFormat, NULL );


	return p3DSample;
}

void COpenALSoundSys::Release3DSampleHandle( LH3DSAMPLE hS )
{
	if( hS == NULL )
		return;

	C3DSample* p3DSample = ( C3DSample* )hS;
	delete p3DSample;
}

void COpenALSoundSys::Stop3DSample( LH3DSAMPLE hS )
{
	if( hS == NULL )
		return;

	C3DSample* p3DSample = ( C3DSample* )hS;
	CSample* pSample = &p3DSample->m_sample;
	StopSample(pSample);
}

void COpenALSoundSys::Start3DSample( LH3DSAMPLE hS )
{
	if( hS == NULL )
		return;

	C3DSample* p3DSample = ( C3DSample* )hS;
	p3DSample->m_sample.Restore( );
	p3DSample->Play( );
}

void COpenALSoundSys::Resume3DSample( LH3DSAMPLE hS )
{
	if( hS == NULL )
		return;

	C3DSample* p3DSample = ( C3DSample* )hS;
	p3DSample->m_sample.Restore( );

	p3DSample->Play( );
	p3DSample->m_status = LS_PLAYING;
	char* m_pcLastError = LastError( );
}

void COpenALSoundSys::End3DSample( LH3DSAMPLE hS )
{
	if( hS == NULL )
		return;

	C3DSample* p3DSample = ( C3DSample* )hS;
	p3DSample->m_sample.Restore( );

	if( p3DSample->m_sample.buffer != 0 )
	{
		m_hResult = p3DSample->m_sample.Stop( true );
	}
	p3DSample->m_status = LS_DONE;

	SetSampleNotify( &p3DSample->m_sample, false );
	char* m_pcLastError = LastError( );
}

sint32 COpenALSoundSys::Init3DSampleFromAddress( LH3DSAMPLE hS, void* pStart,
	uint32 uiLen, void* pWaveFormat, sint32 siPlaybackRate, LTSOUNDFILTERDATA* pFilterData  )
{
	WAVEFORMATEX* cast = (WAVEFORMATEX*)pWaveFormat;
	if( hS == NULL || pStart == NULL || uiLen == 0 || pWaveFormat == NULL )
		return LTFALSE;

	C3DSample* p3DSample = ( C3DSample* )hS;
	CSample* pSample = &p3DSample->m_sample;

	// Modify the pitch.
	WAVEFORMATEX waveFormat = *cast;
	waveFormat.nSamplesPerSec = siPlaybackRate;
	waveFormat.nAvgBytesPerSec = waveFormat.nBlockAlign * waveFormat.nSamplesPerSec;

	if ( !p3DSample->Init( m_hResult, NULL, uiLen, ( WAVEFORMATEX* )&waveFormat, pFilterData ) )
		return LTFALSE;

	pSample->m_pSoundData = (char*)pStart;
	pSample->m_uiSoundDataLen = uiLen;

	if( !pSample->Fill( ))
	{
		p3DSample->Term( );
		return LTFALSE;
	}

	// set up new looping, if appropriate
	if  ( !SetSampleNotify( pSample, true ) )
		return LTFALSE;

	return LTTRUE;
}

static bool ParseWaveFile( void* pWaveFileBlock, void*& rpWaveFormat, uint32& ruiWaveFormatSize,
	void*& rpSampleData, uint32& ruiSampleDataSize, uint32& numFactSamples )
{

	ruiSampleDataSize = ruiWaveFormatSize = 0;
	rpSampleData = rpWaveFormat = NULL;
	if( pWaveFileBlock == NULL )
		return false;

	uint8* pucFileBlock = ( uint8* )pWaveFileBlock;
	const uint8* pucFileEnd = NULL;

	bool bFinished = false;
	while( !bFinished )
	{
		if( pucFileEnd != NULL && pucFileBlock + 2 * sizeof( uint32 ) > pucFileEnd )
			return false;

		uint32 uiChunkId = *( ( uint32* )pucFileBlock );
		pucFileBlock += sizeof( uint32 );

		switch( uiChunkId )
		{
			case CHUNK_ID_RIFF:
			{
				uint32 uiRiffSize = *( ( uint32* )pucFileBlock );
				pucFileBlock += sizeof( uint32 );
				pucFileEnd = pucFileBlock + uiRiffSize;
				break;
			}

			case CHUNK_ID_WAVE:
			{
				// skip this
				break;
//				uint32 uiFmtWord = *( ( uint32* )pucFileBlock );
//				pucFileBlock += sizeof( uint32 );

			}

			case CHUNK_ID_FACT:
			{
				uint32 uiFactSize = *( ( uint32* )pucFileBlock );
				pucFileBlock += sizeof( uint32 );

				numFactSamples = *( uint32* )pucFileBlock;
				pucFileBlock += uiFactSize;
				break;
			}

			case CHUNK_ID_DATA:
			{
				uint32 uiDataSize = *( ( uint32* )pucFileBlock );
				pucFileBlock += sizeof( uint32 );

				rpSampleData = ( void* )pucFileBlock;
				ruiSampleDataSize = uiDataSize;
				pucFileBlock += uiDataSize;

				bFinished = true;
				break;
			}

			case CHUNK_ID_WAVH:
			case CHUNK_ID_GUID:
			{
				// just skip these
				uint32 uiSkipSize = *( ( uint32* )pucFileBlock );
				pucFileBlock += sizeof( uint32 );

				uint32* pucSkipData = ( uint32* )pucFileBlock;
				pucFileBlock += uiSkipSize;
				break;
			}

			case CHUNK_ID_FMT:
			{
				uint32 uiFmtSize = *( ( uint32* )pucFileBlock );
				pucFileBlock += sizeof( uint32 );

				rpWaveFormat = ( void* )pucFileBlock;
				ruiWaveFormatSize = uiFmtSize;
				pucFileBlock += uiFmtSize;
				break;
			}

			default:
			{
				if( pucFileEnd == NULL )
					return false;

				// Skip the chunks that the driver does not use, for example LIST before data.
				uint32 uiSkipSize = *( ( uint32* )pucFileBlock );
				pucFileBlock += sizeof( uint32 ) + uiSkipSize + ( uiSkipSize & 1 );
				break;
			}
		}
	}

	bool bSuccess = ( ( rpWaveFormat != NULL ) && ( rpSampleData != NULL ) );
	return bSuccess;

}

#define DECOMPRESSION_BUFFER_PAD	16384

sint32	COpenALSoundSys::Init3DSampleFromFile( LH3DSAMPLE hS, void* pFile_image,
	sint32 siBlock, sint32 siPlaybackRate, LTSOUNDFILTERDATA* pFilterData )
{
	if( hS == NULL )
		return LTFALSE;

	C3DSample* p3DSample = ( C3DSample* ) hS;
	CSample* pSample = &p3DSample->m_sample;
	WaveFile wave;
	char* PCM;
	unsigned int uncompressedSize;

	bool bSuccess = false;

	uint32 uiWaveFormatSize = 0;
	uint32 uiSampleDataSize = 0;
	uint32 num_fact_samples = 0;

	void* pWaveFormat = NULL;
	void* pSampleData = NULL;

	bSuccess = ParseWaveFile( pFile_image, pWaveFormat, uiWaveFormatSize,
		pSampleData, uiSampleDataSize, num_fact_samples );
	if( !bSuccess )
		return LTFALSE;

	// check if we're a PCM format and convert the compressed data
	// to PCM if not

	WAVEFORMATEX* pWaveFormatEx = ( WAVEFORMATEX* )pWaveFormat;

	// if we have more than one channel, we fail
	// 3D sounds can't be stereo
	if ( pWaveFormatEx->nChannels > 1 )
	{
		printf("3D sample has too many channels!\n");
		return LTFALSE;
	}

	if( pWaveFormatEx->wFormatTag == WAVE_FORMAT_PCM )
	{
		return Init3DSampleFromAddress( hS, pSampleData, uiSampleDataSize, pWaveFormatEx, siPlaybackRate, pFilterData  );
	}
	else if (pWaveFormatEx->wFormatTag == WAVE_FORMAT_IMA_ADPCM)
	{
		WAVEFORMATEX pcmFormat = PCMFormatOfADPCM( pWaveFormatEx );
		PCM = DecodeIMAADPCM( pWaveFormatEx, pSampleData, uiSampleDataSize, num_fact_samples, uiSampleDataSize );
		if( PCM == NULL )
			return LTFALSE;

		if ( !Init3DSampleFromAddress( hS, PCM, uiSampleDataSize, &pcmFormat, siPlaybackRate, pFilterData ) )
		{
			delete [] PCM;
			return LTFALSE;
		}
		pSample->m_bAllocatedSoundData = true;
	}
	else if( pWaveFormatEx->wFormatTag == WAVE_FORMAT_MPEGLAYER3 )
	{
		WAVEFORMATEX pcmFormat = {};
		PCM = mpeg3_decode ((char*)pSampleData, uiSampleDataSize, &uncompressedSize, &pcmFormat);
		if( PCM == NULL )
			return LTFALSE;

		pcmFormat.wFormatTag = WAVE_FORMAT_PCM;
		pcmFormat.nBlockAlign = pcmFormat.nChannels * pcmFormat.wBitsPerSample / 8;
		if( !Init3DSampleFromAddress( hS, PCM, uncompressedSize, &pcmFormat, siPlaybackRate, pFilterData ) )
		{
			delete [] PCM;
			return LTFALSE;
		}
		pSample->m_bAllocatedSoundData = true;
	}
	else
	{
		printf("error in Init3DSampleFromFile - format tag %i not handled yet!\n", pWaveFormatEx->wFormatTag);
		return LTFALSE;
	}

	return LTTRUE;
}

// The volume curve of the retail driver, from 1 (silence) to 127 (SndDrv.dll 0x10007500 and 0x10007e29).
// The result is an amplitude; DirectSound takes hundredths of a dB.
static float GetOpenALVolume(S32 siVolume)
{
	if( siVolume <= MIN_MASTER_VOLUME )
		return 0.0f;
	if( siVolume >= MAX_MASTER_VOLUME )
		return 1.0f;

	const float fMax = ( float )MAX_MASTER_VOLUME;
	const float fPart = ( 1.0f - 1.0f / ( float )siVolume ) * ( fMax / ( fMax - 1.0f ));
	const S32 siLevel = DSBVOLUME_MIN + ( S32 )( powf( fPart, sqrtf( fMax )) * -( float )DSBVOLUME_MIN );
	return siLevel <= DSBVOLUME_MIN ? 0.0f : powf( 10.0f, ( float )siLevel / 2000.0f );
}

void COpenALSoundSys::Set3DSampleVolume( LH3DSAMPLE hS, S32 siVolume )
{
	if( hS == NULL )
		return;

	(( C3DSample* )hS )->m_sample.SetVolume( GetOpenALVolume( siVolume ));
}

U32	COpenALSoundSys::Get3DSampleStatus( LH3DSAMPLE hS )
{
	C3DSample* p3DSample = (C3DSample*) hS;
	return ( p3DSample->m_sample.IsPlaying( ) ? LS_PLAYING : LS_STOPPED );
}

void COpenALSoundSys::Set3DSampleMsPosition( LHSAMPLE hS, sint32 siMilliseconds )
{
	if( hS == NULL )
		return;

	C3DSample* p3DSample = ( C3DSample* )hS;
	SetSampleMsPosition(( LHSAMPLE )&p3DSample->m_sample, siMilliseconds );
}

S32	COpenALSoundSys::Set3DSampleInfo( LH3DSAMPLE hS, LTSOUNDINFO* pInfo )
{
	return 0;
}

void COpenALSoundSys::Set3DSamplePlaybackRate( LH3DSAMPLE hS, S32 siPlayback_rate )
{
}

// The engine makes the volume for the distance, as with the retail driver, which puts both distances of
// DirectSound at the outer radius (SndDrv.dll 0x100077d0).
void COpenALSoundSys::Set3DSampleDistances( LH3DSAMPLE hS, float fMax_dist, float fMin_dist )
{
}

void COpenALSoundSys::Set3DSamplePreference( LH3DSAMPLE hSample, char* sName, void* pVal )
{
}

void COpenALSoundSys::Set3DSampleLoopBlock( LH3DSAMPLE hS, sint32 siLoop_start_offset, sint32 siLoop_end_offset, bool bEnable )
{
	if( hS == NULL )
		return;

	(( C3DSample* )hS )->m_sample.SetLoopBlock( siLoop_start_offset, siLoop_end_offset, bEnable );
}

void COpenALSoundSys::Set3DSampleLoop( LH3DSAMPLE hS, bool bLoop )
{
	if( hS == NULL )
		return;

	C3DSample* p3DSample = ( C3DSample* )hS;
	p3DSample->m_sample.Restore( );

	p3DSample->m_sample.SetLooping( this, bLoop );
}


// Retail SndDrv.dll ignores obstruction and occlusion (vtable 0x1000c1e0, slots 64 to 67: ret 8, and fld 0.0).
static void LogIgnoredOcclusion( const char* pszKind, float fLevel )
{
	static bool s_bLogged = false;
	if( fLevel == 0.0f || s_bLogged )
		return;
	s_bLogged = true;
	printf( "OpenAL: sound %s %.2f ignored, as in the retail driver\n", pszKind, fLevel );
}

void COpenALSoundSys::Set3DSampleObstruction( LH3DSAMPLE hS, float fObstruction )
{
	LogIgnoredOcclusion( "obstruction", fObstruction );
}

float COpenALSoundSys::Get3DSampleObstruction( LH3DSAMPLE hS )
{
	return 0;
}

void COpenALSoundSys::Set3DSampleOcclusion( LH3DSAMPLE hS, float fOcclusion )
{
	LogIgnoredOcclusion( "occlusion", fOcclusion );
}

float COpenALSoundSys::Get3DSampleOcclusion( LH3DSAMPLE hS )
{
	return 0;
}

// 2d sound sample functions
LHSAMPLE COpenALSoundSys::AllocateSampleHandle( LHDIGDRIVER hDig )
{
	CSample* pSample;
	LT_MEM_TRACK_ALLOC(pSample = new CSample,LT_MEM_TYPE_SOUND);

    // Create buffer.
	pSample->Init( m_hResult, NULL, 44100, false );

	SetSampleNotify( pSample, true );

	return pSample;
}

void COpenALSoundSys::ReleaseSampleHandle( LHSAMPLE hS )
{
	if( hS == NULL )
		return;

	CSample* pSample = ( CSample* )hS;

	delete pSample;
}

void COpenALSoundSys::InitSample( LHSAMPLE hS )
{
}

void COpenALSoundSys::StopSample( LHSAMPLE hS )
{
	if( hS == NULL )
		return;

	CSample* pSample = ( CSample* )hS;
	// pSample->Restore( );
	m_hResult = pSample->Stop( true );

	SetSampleNotify( pSample, false );
	char* m_pcLastError = LastError( );
}

void COpenALSoundSys::StartSample( LHSAMPLE hS )
{
	if (hS == nullptr)
		return;

	CSample* pSample = ( CSample* )hS;
	pSample->Restore( );

	m_hResult = pSample->Stop( true );
	m_hResult = pSample->Play( );

	char* m_pcLastError = LastError( );

}

void COpenALSoundSys::ResumeSample( LHSAMPLE hS )
{
	//	LOG_WRITE( g_pLogFile, "ResumeSample( %x )\n", hS );

	if( hS == NULL )
		return;

	CSample* pSample = ( CSample* )hS;
	pSample->Restore( );

	m_hResult = pSample->Play( );
	char* m_pcLastError = LastError( );
}

void COpenALSoundSys::EndSample( LHSAMPLE hS )
{
}

void COpenALSoundSys::SetSampleGain( LHSAMPLE hS, float fGain )
{
	if( hS == NULL )
		return;

	(( CSample* )hS )->SetGain( fGain );
}

void COpenALSoundSys::SetSampleVolume( LHSAMPLE hS, S32 siVolume )
{
	if( hS == NULL )
		return;

	(( CSample* )hS )->SetVolume( GetOpenALVolume( siVolume ));
}

void COpenALSoundSys::SetSampleRoom( LHSAMPLE hS, bool bRoom )
{
	if( hS != NULL )
		(( CSample* )hS )->m_bRoom = bRoom;
}

void COpenALSoundSys::Set3DSampleRoom( LH3DSAMPLE hS, bool bRoom )
{
	if( hS != NULL )
		(( C3DSample* )hS )->m_sample.m_bRoom = bRoom;
}

#ifdef USE_EAX20_HARDWARE_FILTERS
bool COpenALSoundSys::SetEAX20Filter( bool bEnable, LTSOUNDFILTERDATA* pFilterData )
{
	const bool bReverb = bEnable && pFilterData != NULL && pFilterData->uiFilterType == FilterReverb;
	s_Room.Set( bReverb ? ( const LTFILTERREVERB* )pFilterData->pSoundFilter : NULL );
	CSample::ApplyRoomToAll( );
	return s_Room.IsAvailable( );
}
#endif

void COpenALSoundSys::SetSampleOverlap( LHSAMPLE hS, bool bOverlap )
{
	if( hS != NULL )
		(( CSample* )hS )->m_bOverlap = bOverlap;
}

void COpenALSoundSys::SetSamplePan( LHSAMPLE hS, S32 siPan )
{
	if( hS == NULL )
		return;

	(( CSample* )hS )->SetPan( siPan );
}

S32	COpenALSoundSys::GetSampleVolume( LHSAMPLE hS )
{
	return 0;
}

S32	COpenALSoundSys::GetSamplePan( LHSAMPLE hS )
{
	return 0;
}

void COpenALSoundSys::SetSampleUserData( LHSAMPLE hS, U32 uiIndex, uintptr_t siValue )
{
	if( hS == NULL || uiIndex > MAX_USER_DATA_INDEX )
		return;

	CSample* pSample = ( CSample* )hS;
	pSample->m_userData[ uiIndex ] = siValue;
}

void COpenALSoundSys::GetDirectSoundInfo( LHSAMPLE hS, PTDIRECTSOUND* ppDS, PTDIRECTSOUNDBUFFER* ppDSB )
{
}

void COpenALSoundSys::SetSampleType( LHSAMPLE hS, S32 siFormat, U32 uiFlags )
{
}

void COpenALSoundSys::SetSampleReverb( LHSAMPLE hS, float fReverb_level, float fReverb_reflect_time, float fReverb_decay_time )
{
}

void COpenALSoundSys::SetSampleAddress( LHSAMPLE hS, void* pStart, U32 uiLen )
{
}

S32	COpenALSoundSys::SetSampleFile( LHSAMPLE hS, void* pFile_image, S32 siBlock )
{
	return 0;
}

void COpenALSoundSys::SetSamplePlaybackRate( LHSAMPLE hS, S32 siPlayback_rate )
{
}

void COpenALSoundSys::SetSampleLoopBlock( LHSAMPLE hS, S32 siLoop_start_offset, S32 siLoop_end_offset, bool bEnable )
{
	if( hS == NULL )
		return;

	(( CSample* )hS )->SetLoopBlock( siLoop_start_offset, siLoop_end_offset, bEnable );
}

void COpenALSoundSys::SetSampleLoop( LHSAMPLE hS, bool bLoop )
{
	if( hS == NULL )
		return;

	CSample* pSample = ( CSample* )hS;
	pSample->Restore( );

	pSample->SetLooping( this, bLoop );
}

void COpenALSoundSys::SetSampleMsPosition( LHSAMPLE hS, S32 siMilliseconds )
{
	if( hS == NULL )
		return;

	CSample* pSample = ( CSample* )hS;
	pSample->Restore( );

	if( siMilliseconds < 0 )
		siMilliseconds = 0;

	m_hResult = pSample->SetMsPosition( siMilliseconds );

	char* m_pcLastError = LastError( );
}

uintptr_t	COpenALSoundSys::GetSampleUserData( LHSAMPLE hS, U32 uiIndex )
{
	if( hS == NULL || uiIndex > MAX_USER_DATA_INDEX )
		return 0;

	CSample* pSample = ( CSample* )hS;
	return pSample->m_userData[ uiIndex ];
}

uint32		COpenALSoundSys::GetSampleStatus( LHSAMPLE hS )
{
	CSample* pSample = ( CSample* )hS;
	sint32 siStatus = ( pSample->IsPlaying( ) ? LS_PLAYING : LS_STOPPED );
	return siStatus;
}

// old 2d sound stream functions
LHSTREAM COpenALSoundSys::OpenStream( char* sFilename, uint32 nOffset, LHDIGDRIVER hDig, char* sStream, S32 siStream_mem )
{
	LHSTREAM hStream = NULL;
	WaveFile* pWaveFile;
	char* PCM;
	int i;
	bool bSuccess = false;
	unsigned int uncompressedSize;

	uint32 uiWaveFormatSize = 0;
	uint32 uiSampleDataSize = 0;
	uint32 num_fact_samples = 0;

	void* pWaveFormat = NULL;
	void* pSampleData = NULL;

	bSuccess = ParseWaveFile( sStream, pWaveFormat, uiWaveFormatSize,
		pSampleData, uiSampleDataSize, num_fact_samples );
	if( !bSuccess )
		return NULL;

	WAVEFORMATEX* pWaveFormatEx = ( WAVEFORMATEX* )pWaveFormat;

	for(i = 0; i < MAX_WAVE_STREAMS; i++)
	{
		if(!m_WaveStream[i].IsActive())
		{
			PCM = NULL;
			if( pWaveFormatEx->wFormatTag == WAVE_FORMAT_MPEGLAYER3 )
			{
				PCM = mpeg3_decode (sStream, siStream_mem, &uncompressedSize, &m_WaveStream[i].m_wfmt);
			}
			else if( pWaveFormatEx->wFormatTag == WAVE_FORMAT_PCM )
			{
				if( pSampleData == NULL || uiSampleDataSize == 0 )
				{
					printf("error in OpenStream for %s - PCM file has no data\n", sFilename);
				}
				else
				{
					PCM = new char[uiSampleDataSize];
					memcpy( PCM, pSampleData, uiSampleDataSize );
					uncompressedSize = uiSampleDataSize;
					WAVEFORMATEX& wfmt = m_WaveStream[i].m_wfmt;
					memset( &wfmt, 0, sizeof( wfmt ));
					memcpy( &wfmt, pWaveFormat, uiWaveFormatSize < sizeof( wfmt ) ? uiWaveFormatSize : sizeof( wfmt ));
				}
			}
			else if (pWaveFormatEx->wFormatTag == WAVE_FORMAT_IMA_ADPCM)
			{
				PCM = DecodeIMAADPCM( pWaveFormatEx, pSampleData, uiSampleDataSize, num_fact_samples, uncompressedSize );
				m_WaveStream[i].m_wfmt = PCMFormatOfADPCM( pWaveFormatEx );
				if( PCM == NULL )
					printf("error in OpenStream for %s - ADPCM file has no valid data\n", sFilename);
			}
			else
			{
				printf("error in OpenStream for %s - format %i not handled yet!\n", sFilename, pWaveFormatEx->wFormatTag);
			}

			if(PCM == NULL)
			{
				return NULL;
			}
			else
			{
				break;
			}
		}
	}

	// Error: all streams are full (max = MAX_WAVE_STREAMS)
	if(i == MAX_WAVE_STREAMS)
		return NULL;

	pWaveFile = &m_WaveStream[i];

	CStream* pStream;
	LT_MEM_TRACK_ALLOC(pStream = new CStream( m_pStreams, NULL ),LT_MEM_TYPE_SOUND);

	pStream->Reset();

	pStream->Init( m_hResult, NULL, uncompressedSize, false, NULL );
	pStream->m_pSoundData = PCM;
	pStream->m_bAllocatedSoundData = true;
	pStream->m_uiSoundDataLen = uncompressedSize;
	pStream->m_pWaveFile = pWaveFile;
	pStream->m_uiNextWriteOffset = 0;
	pStream->m_waveFormat = pWaveFile->m_wfmt;

	if ( !pStream->FillBuffer( this ) )
	{
		return NULL;
	}

	hStream = ( LHSTREAM )pStream;

	return hStream;
}

void COpenALSoundSys::SetStreamLoop( LHSTREAM hStream, bool bLoop )
{
	if( hStream == NULL )
		return;

	(( CStream* )hStream )->SetLooping( this, bLoop );
}

void COpenALSoundSys::SetStreamPlaybackRate( LHSTREAM hStream, S32 siRate )
{
	CStream* pStream = ( CStream* )hStream;
	if( pStream == NULL || siRate <= 0 || pStream->m_waveFormat.nSamplesPerSec == 0 )
		return;

	pStream->m_fPitch = ( float )siRate / ( float )pStream->m_waveFormat.nSamplesPerSec;
}

void COpenALSoundSys::SetStreamMsPosition( LHSTREAM hS, S32 siMilliseconds )
{
	if( hS == NULL )
		return;

	if( siMilliseconds < 0 )
		siMilliseconds = 0;

	CStream* pStream = ( CStream* )hS;
	m_hResult = pStream->SetMsPosition( siMilliseconds );
	char* m_pcLastError = LastError( );
}

void COpenALSoundSys::SetStreamUserData( LHSTREAM hS, U32 uiIndex, S32 siValue)
{
}

S32	COpenALSoundSys::GetStreamUserData( LHSTREAM hS, U32 uiIndex)
{
	return 0;
}

// new 2d sound stream functions
void COpenALSoundSys::CloseStream( LHSTREAM hStream )
{
	PauseStream( hStream, 1 );
	for(int i = 0; i < MAX_WAVE_STREAMS; i++)
	{
		if(m_WaveStream[i].GetStream() == hStream)
		{
			m_WaveStream[i].Close();
			break;
		}
	}
	CStream* pStream = ( CStream* )hStream;
	delete pStream;
}

void COpenALSoundSys::StartStream( LHSTREAM hStream )
{
	CStream* pStream = ( CStream* )hStream;
	pStream->Stop( true );
	pStream->Play( );
}

void COpenALSoundSys::PauseStream( LHSTREAM hStream, S32 siOnOff )
{
	CStream* pStream = ( CStream* )hStream;
	if( siOnOff == 1 )
		pStream->Stop( false );
	else
	{
		pStream->Play( );
	}
}

void COpenALSoundSys::ResetStream( LHSTREAM hStream )
{
}

void COpenALSoundSys::SetStreamVolume( LHSTREAM hStream, S32 siVolume )
{
	SetSampleVolume(hStream, siVolume);
}

void COpenALSoundSys::SetStreamPan( LHSTREAM hStream, S32 siPan )
{
	SetSamplePan( hStream, siPan );
}

S32	COpenALSoundSys::GetStreamVolume( LHSTREAM hStream )
{
	return 0;
}

S32	COpenALSoundSys::GetStreamPan( LHSTREAM hStream )
{
	return 0;
}

uint32 COpenALSoundSys::GetStreamStatus( LHSTREAM hStream )
{
	return GetSampleStatus( hStream );
}

sint32 COpenALSoundSys::GetStreamBufferParam( LHSTREAM hStream, uint32 uiParam )
{
	return 0;
}

void COpenALSoundSys::ClearStreamBuffer( LHSTREAM hStream, bool bClearStreamDataQueue )
{
}

bool COpenALSoundSys::QueueStreamData( LHSTREAM, uint8* pucPCMSoundData, uint uiNumBytes )
{
	return false;
}

sint32 COpenALSoundSys::GetStreamDataQueueSize( LHSTREAM hStream )
{
	return 0;
}

// wave file decompression functons
S32	COpenALSoundSys::DecompressADPCM( LTSOUNDINFO* pInfo, void** ppOutData, U32* puiOutSize )
{
	return 0;
}

S32	COpenALSoundSys::DecompressASI( void* pInData, U32 uiInSize, char* sFilename_ext, void** ppWav, U32* puiWavSize, LTLENGTHYCB fnCallback )
{
	return 0;
}

bool COpenALSoundSys::SetSampleNotify( CSample* pSample, bool bEnable )
{

	return true;
}

sint32 COpenALSoundSys::InitSampleFromAddress( LHSAMPLE hS, void* pStart, uint32 uiLen, void* pWaveFormat, sint32 siPlaybackRate, LTSOUNDFILTERDATA* pFilterData )
{
//	LOG_WRITE( g_pLogFile, "InitSampleFromAddress( %x, %x, %d )\n", hS, pStart, uiLen );
	WAVEFORMATEX* cast = (WAVEFORMATEX*)pWaveFormat;
	if( hS == NULL || pStart == NULL || uiLen == 0 || !pWaveFormat )
		return LTFALSE;

	// Modify the pitch.
	WAVEFORMATEX waveFormat = *cast;
	waveFormat.nSamplesPerSec = siPlaybackRate;
	waveFormat.nAvgBytesPerSec = waveFormat.nBlockAlign * waveFormat.nSamplesPerSec;
	CSample* pSample = ( CSample* )hS;
	if( !pSample->Init( m_hResult, NULL, uiLen, false, ( WAVEFORMATEX* )&waveFormat, pFilterData ))
		return LTFALSE;

	pSample->m_pSoundData = (char*)pStart;
	pSample->m_uiSoundDataLen = uiLen;

	if( !pSample->Fill( ))
	{
		pSample->Term( );
		return LTFALSE;
	}

	SetSampleNotify( pSample, true );

	return LTTRUE;
}

sint32 COpenALSoundSys::InitSampleFromFile( LHSAMPLE hS, void* pFile_image, sint32 siBlock, sint32 siPlaybackRate, LTSOUNDFILTERDATA* pFilterData )
{
	if( hS == NULL )
		return LTFALSE;

	CSample* pSample = ( CSample* ) hS;
	WaveFile wave;
	char* PCM;

	bool bSuccess = false;
	unsigned int uncompressedSize;

	uint32 uiWaveFormatSize = 0;
	uint32 uiSampleDataSize = 0;
	uint32 num_fact_samples = 0;

	void* pWaveFormat = NULL;
	void* pSampleData = NULL;

	bSuccess = ParseWaveFile( pFile_image, pWaveFormat, uiWaveFormatSize,
		pSampleData, uiSampleDataSize, num_fact_samples );
	if( !bSuccess )
		return LTFALSE;

	WAVEFORMATEX* pWaveFormatEx = ( WAVEFORMATEX* )pWaveFormat;

	if( pWaveFormatEx->wFormatTag == WAVE_FORMAT_MPEGLAYER3 )
	{
		WAVEFORMATEX pcmFormat = {};
		PCM = mpeg3_decode ((char*)pSampleData, uiSampleDataSize, &uncompressedSize, &pcmFormat);
		if( PCM == NULL )
			return LTFALSE;

		pcmFormat.wFormatTag = WAVE_FORMAT_PCM;
		pcmFormat.nBlockAlign = pcmFormat.nChannels * pcmFormat.wBitsPerSample / 8;
		if( !InitSampleFromAddress( hS, PCM, uncompressedSize, &pcmFormat, siPlaybackRate, pFilterData ) )
		{
			delete [] PCM;
			return LTFALSE;
		}
		pSample->m_bAllocatedSoundData = true;
	}
	else if( pWaveFormatEx->wFormatTag == WAVE_FORMAT_PCM )
	{
		return InitSampleFromAddress(hS, pSampleData, uiSampleDataSize, pWaveFormatEx, siPlaybackRate, pFilterData);
	}
	else if (pWaveFormatEx->wFormatTag == WAVE_FORMAT_IMA_ADPCM)
	{
		WAVEFORMATEX pcmFormat = PCMFormatOfADPCM( pWaveFormatEx );
		PCM = DecodeIMAADPCM( pWaveFormatEx, pSampleData, uiSampleDataSize, num_fact_samples, uiSampleDataSize );
		if( PCM == NULL )
			return LTFALSE;

			if ( !InitSampleFromAddress( hS, PCM, uiSampleDataSize, &pcmFormat, siPlaybackRate, pFilterData ) )
		{
			delete [] PCM;
			return LTFALSE;
		}
		pSample->m_bAllocatedSoundData = true;
	}
	else
	{
		printf("error in InitSampleFromFile - format tag %i not handled yet!\n", pWaveFormatEx->wFormatTag);
		return LTFALSE;
	}

	return LTTRUE;
}

COpenALSoundSys COpenALSoundSys::m_OpenALSoundSys;
const char* COpenALSoundSys::m_pCOpenALSoundSysDesc = "OpenAL Soft";

const char* copenal_GetSoundDesc()
{
	return COpenALSoundSys::m_pCOpenALSoundSysDesc;
}

ILTSoundSys* copenal_MakeSoundSys()
{
	return &COpenALSoundSys::m_OpenALSoundSys;
}
