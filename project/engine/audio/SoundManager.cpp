#include "SoundManager.h"
#include "StringUtility.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#pragma comment(lib,"mfplat.lib")
#pragma comment(lib,"Mfreadwrite.lib")
#pragma comment(lib,"mfuuid.lib")
#pragma comment(lib,"xaudio2.lib")

using Microsoft::WRL::ComPtr;
std::unique_ptr<SoundManager> SoundManager::instance = nullptr;

void SoundManager::Initialize() {
	if (mediaStarted_) return;
	if (FAILED(XAudio2Create(&xAudio2)) || FAILED(xAudio2->CreateMasteringVoice(&masterVoice_))) {
		OutputDebugStringA("[Sound] Audio output unavailable.\n");
		Finalize();
		return;
	}

	XAUDIO2_VOICE_DETAILS details{};
	masterVoice_->GetVoiceDetails(&details);
	if (FAILED(xAudio2->CreateSubmixVoice(&bgmSubmixVoice_, details.InputChannels, details.InputSampleRate)) ||
		FAILED(xAudio2->CreateSubmixVoice(&seSubmixVoice_, details.InputChannels, details.InputSampleRate)) ||
		FAILED(MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET))) {
		OutputDebugStringA("[Sound] Audio initialization failed.\n");
		Finalize();
		return;
	}
	mediaStarted_ = true;
	SetVolume(SoundType::BGM, bgmVolume_);
	SetVolume(SoundType::SE, seVolume_);
}

SoundData SoundManager::SoundLoadFile(const std::string& filename) {
	if (!mediaStarted_ || filename.empty()) return {};
	const std::filesystem::path relative(StringUtility::ConvertString(filename));
	if (relative.has_root_path() || std::find(relative.begin(), relative.end(), L"..") != relative.end()) return {};
	const auto path = L"Resource/Sounds" / relative;
	constexpr DWORD stream = MF_SOURCE_READER_FIRST_AUDIO_STREAM;
	ComPtr<IMFSourceReader> reader;
	ComPtr<IMFMediaType> pcm, output;
	if (FAILED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader)) ||
		FAILED(MFCreateMediaType(&pcm)) ||
		FAILED(pcm->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
		FAILED(pcm->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM)) ||
		FAILED(reader->SetCurrentMediaType(stream, nullptr, pcm.Get())) ||
		FAILED(reader->GetCurrentMediaType(stream, &output))) return {};

	SoundData data{};
	WAVEFORMATEX* format = nullptr;
	UINT32 size = 0;
	if (FAILED(MFCreateWaveFormatExFromMFMediaType(output.Get(), &format, &size))) return {};
	// 多チャンネルの場合は WAVEFORMATEX に続くチャンネルマスクなども保持する。
	const bool valid = size >= sizeof(WAVEFORMATEX) && size <= sizeof(data.format) &&
		sizeof(WAVEFORMATEX) + format->cbSize <= size;
	if (valid) memcpy(&data.format, format, size);
	CoTaskMemFree(format);
	if (!valid) return {};

	for (;;) {
		ComPtr<IMFSample> sample;
		DWORD flags = 0;
		if (FAILED(reader->ReadSample(stream, 0, nullptr, &flags, nullptr, &sample)) ||
			(flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))) return {};
		if (sample) {
			ComPtr<IMFMediaBuffer> buffer;
			BYTE* bytes = nullptr;
			DWORD length = 0;
			if (FAILED(sample->ConvertToContiguousBuffer(&buffer)) ||
				FAILED(buffer->Lock(&bytes, nullptr, &length))) return {};
			if (data.pBuffer.size() + length > XAUDIO2_MAX_BUFFER_BYTES) {
				buffer->Unlock();
				return {};
			}
			data.pBuffer.insert(data.pBuffer.end(), bytes, bytes + length);
			buffer->Unlock();
		}
		if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
	}
	return data;
}

const SoundData* SoundManager::GetOrLoad(const std::string& filename) {
	if (auto it = clips_.find(filename); it != clips_.end()) return &it->second;
	SoundData data = SoundLoadFile(filename);
	if (data.pBuffer.empty()) {
		OutputDebugStringW(StringUtility::ConvertString("[Sound] Could not load: " + filename + "\n").c_str());
		return nullptr;
	}
	return &clips_.emplace(filename, std::move(data)).first->second;
}

std::shared_ptr<SoundPlayback> SoundManager::PlayFile(const SoundComponentData& settings) {
	const SoundData* clip = GetOrLoad(settings.file);
	if (!clip) return nullptr;

	XAUDIO2_SEND_DESCRIPTOR send{ 0, settings.type == SoundType::BGM ? bgmSubmixVoice_ : seSubmixVoice_ };
	XAUDIO2_VOICE_SENDS sends{ 1, &send };
	auto playback = std::make_shared<SoundPlayback>();
	if (FAILED(xAudio2->CreateSourceVoice(&playback->voice_, &clip->format.Format, 0,
		XAUDIO2_DEFAULT_FREQ_RATIO, nullptr, &sends))) return nullptr;
	playback->destination_ = send.pOutputVoice;

	XAUDIO2_BUFFER buffer{};
	buffer.pAudioData = clip->pBuffer.data();
	buffer.AudioBytes = static_cast<UINT32>(clip->pBuffer.size());
	buffer.Flags = XAUDIO2_END_OF_STREAM;
	// 間隔ありの場合は 1 回ずつ再生し、SoundComponent 側で次の開始を制御する。
	buffer.LoopCount = settings.UsesContinuousLoop() ? XAUDIO2_LOOP_INFINITE : 0;
	playback->SetVolume(settings.volume);
	playback->SetPan(settings.pan);
	playback->SetPitch(settings.pitchSemitones);
	if (FAILED(playback->voice_->SubmitSourceBuffer(&buffer)) || FAILED(playback->voice_->Start())) return nullptr;

	std::erase_if(playbacks_, [](const auto& entry) { return entry.expired(); });
	playbacks_.push_back(playback);
	return playback;
}

void SoundPlayback::Stop() {
	if (voice_) {
		voice_->DestroyVoice();
		voice_ = nullptr;
		destination_ = nullptr;
	}
}

bool SoundPlayback::IsPlaying() const {
	if (!voice_) return false;
	XAUDIO2_VOICE_STATE state{};
	voice_->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
	return state.BuffersQueued != 0;
}

void SoundPlayback::SetVolume(float volume) {
	if (voice_) voice_->SetVolume(std::clamp(volume, 0.0f, 1.0f));
}

void SoundPlayback::SetPan(float pan) {
	pan = std::clamp(pan, -1.0f, 1.0f);
	if (!voice_ || pan == pan_) return;

	XAUDIO2_VOICE_DETAILS source{}, destination{};
	voice_->GetVoiceDetails(&source);
	destination_->GetVoiceDetails(&destination);
	const UINT32 inputs = source.InputChannels;
	const UINT32 outputs = destination.InputChannels;
	if (outputs < 2) return; // モノラル出力では元の音を維持する。

	// 中央に戻したときにステレオやサラウンドの元の定位を復元する。
	if (originalMatrix_.empty()) {
		originalMatrix_.resize(inputs * outputs);
		voice_->GetOutputMatrix(destination_, inputs, outputs, originalMatrix_.data());
		panMatrix_.resize(originalMatrix_.size());
	}

	// XAudio2 の行列は出力チャンネルごとに入力が並ぶ。
	// 端では全入力の平均を片側だけに送り、反対側にしかない音も残す。
	const float amount = std::abs(pan);
	const UINT32 offset = pan > 0.0f ? inputs : 0;
	for (size_t i = 0; i < panMatrix_.size(); ++i) {
		panMatrix_[i] = originalMatrix_[i] * (1.0f - amount);
	}
	for (UINT32 i = 0; i < inputs; ++i) {
		panMatrix_[offset + i] += amount / static_cast<float>(inputs);
	}
	if (SUCCEEDED(voice_->SetOutputMatrix(destination_, inputs, outputs, panMatrix_.data()))) {
		pan_ = pan;
	} else {
		OutputDebugStringA("[Sound] Could not set pan.\n");
	}
}

void SoundPlayback::SetPitch(int semitones) {
	if (!voice_) return;
	constexpr int limit = SoundComponentData::kPitchLimit;
	const float pitch = static_cast<float>(std::clamp(semitones, -limit, limit));
	// 12 半音で周波数は 2 倍。ボイスの既定の上限も 2 倍。
	voice_->SetFrequencyRatio(std::exp2(pitch / 12.0f));
}

void SoundManager::Load(const std::string& name, const std::string& filename, SoundType type) {
	if (!sounds_.contains(name) && GetOrLoad(filename)) {
		sounds_[name].settings = { filename, type };
	}
}

void SoundManager::Play(const std::string& name, bool loop) {
	auto it = sounds_.find(name);
	if (it == sounds_.end()) return;
	auto& sound = it->second;
	sound.playback.reset();
	sound.settings.loop = loop;
	sound.playback = PlayFile(sound.settings);
}

void SoundManager::Stop(const std::string& name) {
	if (auto it = sounds_.find(name); it != sounds_.end()) it->second.playback.reset();
}

void SoundManager::SetVolume(SoundType type, float volume) {
	if (type == SoundType::BGM) {
		bgmVolume_ = volume;
		if (bgmSubmixVoice_) {
			bgmSubmixVoice_->SetVolume(bgmVolume_);
		}
	} else {
		seVolume_ = volume;
		if (seSubmixVoice_) {
			seSubmixVoice_->SetVolume(seVolume_);
		}
	}
}

float SoundManager::GetVolume(SoundType type) const {
	return (type == SoundType::BGM) ? bgmVolume_ : seVolume_;
}

void SoundManager::SetMasterVolume(float volume) {
	if (masterVoice_) {
		masterVoice_->SetVolume(volume);
	}
}

SoundManager* SoundManager::GetInstance() {
	if (instance == nullptr) {
		instance = std::make_unique <SoundManager>();
	}
	return instance.get();
}


void SoundManager::Finalize() {
	// シーンが残っていても、PCM とサブミックスを解放する前に全ボイスを破棄する。
	for (const auto& entry : playbacks_) {
		if (auto playback = entry.lock()) playback->Stop();
	}
	playbacks_.clear();
	sounds_.clear();
	clips_.clear();

	// サブミックスボイス → マスターボイスの順で解放
	if (bgmSubmixVoice_) {
		bgmSubmixVoice_->DestroyVoice();
		bgmSubmixVoice_ = nullptr;
	}
	if (seSubmixVoice_) {
		seSubmixVoice_->DestroyVoice();
		seSubmixVoice_ = nullptr;
	}
	if (masterVoice_) {
		masterVoice_->DestroyVoice();
		masterVoice_ = nullptr;
	}

	if (mediaStarted_) {
		MFShutdown();
		mediaStarted_ = false;
	}
	xAudio2.Reset();
}
