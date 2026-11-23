#include "Pop3Sound.h"
#include "Pop3Debug.h"
#include <SFML/Audio.hpp>
#include <SFML/Audio/PlaybackDevice.hpp>
#include <SFML/System/Err.hpp>

#include <Poco/UnicodeConverter.h>
#include <filesystem>
#include <mutex>
#include <streambuf>
#include <string>
#include <vector>

// Game paths are UTF-8; fs::path built from char* would decode them with
// the ANSI codepage (independent of the CRT locale), so widen first.
static std::filesystem::path widenPath(const char* utf8)
{
	std::wstring wide;
	Poco::UnicodeConverter::toUTF16(std::string(utf8), wide);
	return std::filesystem::path(wide);
}

// SFML reports every audio failure (unreadable or undecodable file, no output
// device, backend start-up) only on sf::err(), which is stderr and invisible in
// a windowed build. Forward it to the game log so a silent install leaves a
// trace. Installed lazily on first use, never from a static initialiser. The
// sink is leaked on purpose: SFML's audio thread may still write to it while
// statics are being destroyed.
namespace
{
    class SfmlErrToLog : public std::streambuf
    {
    public:
        int_type overflow(int_type c) override
        {
            std::lock_guard<std::mutex> lock(m_mu);
            if (c == traits_type::eof())
                return traits_type::not_eof(c);
            if (c == '\n')
                emitLine();
            else if (m_line.size() < 512)
                m_line.push_back(static_cast<char>(c));
            return c;
        }

        int sync() override
        {
            std::lock_guard<std::mutex> lock(m_mu);
            emitLine();
            return 0;
        }

    private:
        void emitLine()
        {
            if (m_line.empty())
                return;
            Pop3Debug::trace("[audio] %s", m_line.c_str());
            m_line.clear();
        }

        std::mutex  m_mu;
        std::string m_line;
    };

    void installErrSink()
    {
        static bool installed = false;
        if (installed)
            return;
        installed = true;
        sf::err().rdbuf(new SfmlErrToLog());
    }
}

static sf::SoundBuffer* asBuffer(void* p) { return static_cast<sf::SoundBuffer*>(p); }
static sf::Sound*       asSound(void* p)  { return static_cast<sf::Sound*>(p); }
static sf::Music*       asMusic(void* p)  { return static_cast<sf::Music*>(p); }

// ---------------------------------------------------------------------------
// Pop3SoundBuffer
// ---------------------------------------------------------------------------

Pop3SoundBuffer::Pop3SoundBuffer()
	: impl(new sf::SoundBuffer())
{
}

Pop3SoundBuffer::~Pop3SoundBuffer()
{
	delete asBuffer(impl);
}

Pop3SoundBuffer::Pop3SoundBuffer(const Pop3SoundBuffer& other)
	: impl(new sf::SoundBuffer(*asBuffer(other.impl)))
{
}

Pop3SoundBuffer& Pop3SoundBuffer::operator=(const Pop3SoundBuffer& other)
{
	if (this != &other)
		*asBuffer(impl) = *asBuffer(other.impl);
	return *this;
}

Pop3SoundBuffer::Pop3SoundBuffer(Pop3SoundBuffer&& other) noexcept
	: impl(other.impl)
{
	other.impl = nullptr;
}

Pop3SoundBuffer& Pop3SoundBuffer::operator=(Pop3SoundBuffer&& other) noexcept
{
	if (this != &other)
	{
		delete asBuffer(impl);
		impl = other.impl;
		other.impl = nullptr;
	}
	return *this;
}

bool Pop3SoundBuffer::loadFromFile(const char* path)
{
	installErrSink();
	return asBuffer(impl)->loadFromFile(widenPath(path));
}

// ---------------------------------------------------------------------------
// Pop3SoundChannel
// ---------------------------------------------------------------------------

// sf::Sound requires a SoundBuffer at construction in SFML 3, so impl starts
// null and is allocated lazily on the first setBuffer() call.
Pop3SoundChannel::Pop3SoundChannel()
	: impl(nullptr)
{
}

Pop3SoundChannel::~Pop3SoundChannel()
{
	delete asSound(impl);
}

void Pop3SoundChannel::setBuffer(const Pop3SoundBuffer& buffer)
{
	installErrSink();
	if (!impl)
		impl = new sf::Sound(*asBuffer(buffer.impl));
	else
		asSound(impl)->setBuffer(*asBuffer(buffer.impl));
}

void Pop3SoundChannel::play()
{
	if (impl) asSound(impl)->play();
}

void Pop3SoundChannel::stop()
{
	if (impl) asSound(impl)->stop();
}

void Pop3SoundChannel::pause()
{
	if (impl) asSound(impl)->pause();
}

Pop3SoundChannel::Status Pop3SoundChannel::getStatus() const
{
	if (!impl) return Stopped;
	return static_cast<Status>(static_cast<int>(asSound(impl)->getStatus()));
}

void Pop3SoundChannel::setVolume(float volume)
{
	if (impl) asSound(impl)->setVolume(volume);
}

float Pop3SoundChannel::getVolume() const
{
	if (!impl) return 0.f;
	return asSound(impl)->getVolume();
}

void Pop3SoundChannel::setPitch(float pitch)
{
	if (impl) asSound(impl)->setPitch(pitch);
}

void Pop3SoundChannel::setLoop(bool loop)
{
	if (impl) asSound(impl)->setLooping(loop);
}

void Pop3SoundChannel::setPosition(float x, float y, float z)
{
	if (impl) asSound(impl)->setPosition({x, y, z});
}

void Pop3SoundChannel::getPosition(float& x, float& y, float& z) const
{
	if (!impl) { x = y = z = 0.f; return; }
	sf::Vector3f pos = asSound(impl)->getPosition();
	x = pos.x;
	y = pos.y;
	z = pos.z;
}

void Pop3SoundChannel::setRelativeToListener(bool relative)
{
	if (impl) asSound(impl)->setRelativeToListener(relative);
}

void Pop3SoundChannel::setMinDistance(float distance)
{
	if (impl) asSound(impl)->setMinDistance(distance);
}

void Pop3SoundChannel::setAttenuation(float attenuation)
{
	if (impl) asSound(impl)->setAttenuation(attenuation);
}

// ---------------------------------------------------------------------------
// Pop3MusicStream
// ---------------------------------------------------------------------------

// sf::Music (AudioResource) initialises the miniaudio backend on construction.
// Doing that at static-init time (before the rest of the program is ready)
// corrupts the CRT state and crashes unrelated static initialisers, so impl
// starts null and is allocated lazily on the first openFromFile() call.
Pop3MusicStream::Pop3MusicStream()
	: impl(nullptr)
{
}

Pop3MusicStream::~Pop3MusicStream()
{
	delete asMusic(impl);
}

bool Pop3MusicStream::openFromFile(const char* path)
{
	installErrSink();
	if (!impl)
		impl = new sf::Music();
	return asMusic(impl)->openFromFile(widenPath(path));
}

void Pop3MusicStream::play()
{
	if (impl) asMusic(impl)->play();
}

void Pop3MusicStream::stop()
{
	if (impl) asMusic(impl)->stop();
}

void Pop3MusicStream::pause()
{
	if (impl) asMusic(impl)->pause();
}

Pop3MusicStream::Status Pop3MusicStream::getStatus() const
{
	if (!impl) return Stopped;
	return static_cast<Status>(static_cast<int>(asMusic(impl)->getStatus()));
}

void Pop3MusicStream::setVolume(float volume)
{
	if (impl) asMusic(impl)->setVolume(volume);
}

float Pop3MusicStream::getVolume() const
{
	if (!impl) return 0.f;
	return asMusic(impl)->getVolume();
}

void Pop3MusicStream::setLoop(bool loop)
{
	if (impl) asMusic(impl)->setLooping(loop);
}

bool Pop3MusicStream::getLoop() const
{
	if (!impl) return false;
	return asMusic(impl)->isLooping();
}

int Pop3MusicStream::getDurationMs() const
{
	if (!impl) return 0;
	return asMusic(impl)->getDuration().asMilliseconds();
}

int Pop3MusicStream::getPlayingOffsetMs() const
{
	if (!impl) return 0;
	return asMusic(impl)->getPlayingOffset().asMilliseconds();
}

// ---------------------------------------------------------------------------
// Pop3AudioListener
// ---------------------------------------------------------------------------

void Pop3AudioListener::setPosition(float x, float y, float z)
{
	sf::Listener::setPosition({x, y, z});
}

void Pop3AudioListener::setDirection(float x, float y, float z)
{
	sf::Listener::setDirection({x, y, z});
}

void Pop3AudioListener::getPosition(float& x, float& y, float& z)
{
	sf::Vector3f pos = sf::Listener::getPosition();
	x = pos.x;
	y = pos.y;
	z = pos.z;
}

void Pop3AudioListener::getDirection(float& x, float& y, float& z)
{
	sf::Vector3f dir = sf::Listener::getDirection();
	x = dir.x;
	y = dir.y;
	z = dir.z;
}

// ---------------------------------------------------------------------------
// Pop3AudioDevice
// ---------------------------------------------------------------------------

// Cached device list - refreshed by getDeviceCount(). Kept as stable
// storage so getDeviceName() pointers remain valid while the options
// screen is open (the game copies what it persists).
static std::vector<std::string> s_playbackDevices;
static std::string              s_currentDeviceName;
// True once a device was selected by name. Until then the engine still holds
// its initial device, which follows the OS default and re-routes with it.
static bool                     s_deviceChosenByName = false;

int Pop3AudioDevice::getDeviceCount()
{
	installErrSink();
	s_playbackDevices = sf::PlaybackDevice::getAvailableDevices();
	return static_cast<int>(s_playbackDevices.size());
}

const char* Pop3AudioDevice::getDeviceName(int index)
{
	if (index < 0 || index >= static_cast<int>(s_playbackDevices.size()))
		return "";
	return s_playbackDevices[static_cast<size_t>(index)].c_str();
}

bool Pop3AudioDevice::setDevice(const char* name)
{
	installErrSink();
	if (!name || !name[0])
		return setDeviceToDefault();
	const bool ok = sf::PlaybackDevice::setDevice(std::string(name));
	if (ok)
		s_deviceChosenByName = true;
	return ok;
}

bool Pop3AudioDevice::setDeviceToDefault()
{
#if SFML_VERSION_MAJOR > 3 || (SFML_VERSION_MAJOR == 3 && SFML_VERSION_MINOR >= 1)
	// Select the default by null id, not by name: a named device disables the OS's stream re-routing.
	const bool ok = sf::PlaybackDevice::setDeviceToDefault();
	if (ok)
		s_deviceChosenByName = false;
	return ok;
#else
	// SFML < 3.1 (x64 still links 3.0.2) has no setDeviceToDefault(): the default can only be pinned by name,
	// and a pinned device stops following the OS default. While no device was chosen by name the engine is
	// still on its initial, re-routing default, so asking for the default is already satisfied - pinning it
	// here would only remove the re-routing.
	if (!s_deviceChosenByName)
		return true;
	auto def = sf::PlaybackDevice::getDefaultDevice();
	return def.has_value() ? sf::PlaybackDevice::setDevice(*def) : false;
#endif
}

bool Pop3AudioDevice::isCurrentDeviceDefault()
{
	return sf::PlaybackDevice::getDevice() == sf::PlaybackDevice::getDefaultDevice();
}

const char* Pop3AudioDevice::getCurrentDeviceName()
{
	const auto dev = sf::PlaybackDevice::getDevice();
	s_currentDeviceName = dev ? *dev : std::string();
	return s_currentDeviceName.c_str();
}
