/*
    Duotone: the emulator core's platform (Platform.h) for a unit test that makes an NDS without
    running it (GPL-3.0, same as melonDS). The software renderer's thread and locks are real; there
    are no files, network, microphone, camera or sound decoder.
*/
#include <condition_variable>
#include <mutex>
#include <thread>

#include "Platform.h"

namespace melonDS::Platform
{
struct Thread { std::thread of; };
struct Mutex { std::mutex of; };
struct Semaphore { std::mutex lock; std::condition_variable changed; int count = 0; };

void SignalStop(StopReason, void*) {}
void Log(LogLevel, const char*, ...) {}

Thread* Thread_Create(std::function<void()> func) { return new Thread {std::thread(std::move(func))}; }
void Thread_Free(Thread* thread) { delete thread; }
void Thread_Wait(Thread* thread) { if (thread->of.joinable()) thread->of.join(); }

Mutex* Mutex_Create() { return new Mutex; }
void Mutex_Free(Mutex* mutex) { delete mutex; }
void Mutex_Lock(Mutex* mutex) { mutex->of.lock(); }
void Mutex_Unlock(Mutex* mutex) { mutex->of.unlock(); }

Semaphore* Semaphore_Create() { return new Semaphore; }
void Semaphore_Free(Semaphore* sema) { delete sema; }
void Semaphore_Reset(Semaphore* sema) { const std::lock_guard held(sema->lock); sema->count = 0; }
void Semaphore_Wait(Semaphore* sema)
{
    std::unique_lock held(sema->lock);
    sema->changed.wait(held, [sema] { return sema->count > 0; });
    sema->count--;
}
void Semaphore_Post(Semaphore* sema, int count)
{
    { const std::lock_guard held(sema->lock); sema->count += count; }
    sema->changed.notify_all();
}

FileHandle* OpenFile(const std::string&, FileMode) { return nullptr; }
FileHandle* OpenLocalFile(const std::string&, FileMode) { return nullptr; }
bool LocalFileExists(const std::string&) { return false; }
bool FileExists(const std::string&) { return false; }
bool CheckFileWritable(const std::string&) { return false; }
std::string GetLocalFilePath(const std::string& name) { return name; }
bool CloseFile(FileHandle*) { return false; }
bool IsEndOfFile(FileHandle*) { return true; }
bool FileReadLine(char*, int, FileHandle*) { return false; }
u64 FilePosition(FileHandle*) { return 0; }
bool FileSeek(FileHandle*, s64, FileSeekOrigin) { return false; }
void FileRewind(FileHandle*) {}
u64 FileRead(void*, u64, u64, FileHandle*) { return 0; }
bool FileFlush(FileHandle*) { return false; }
u64 FileWrite(const void*, u64, u64, FileHandle*) { return 0; }
u64 FileWriteFormatted(FileHandle*, const char*, ...) { return 0; }
u64 FileLength(FileHandle*) { return 0; }
void WriteNDSSave(const u8*, u32, u32, u32, void*) {}
void WriteGBASave(const u8*, u32, u32, u32, void*) {}
void WriteFirmware(const Firmware&, u32, u32, void*) {}
void WriteDateTime(int, int, int, int, int, int, void*) {}

void MP_Begin(void*) {}
void MP_End(void*) {}
int MP_SendPacket(u8*, int, u64, void*) { return 0; }
int MP_RecvPacket(u8*, u64*, void*) { return 0; }
int MP_SendCmd(u8*, int, u64, void*) { return 0; }
int MP_SendReply(u8*, int, u64, u16, void*) { return 0; }
int MP_SendAck(u8*, int, u64, void*) { return 0; }
int MP_RecvHostPacket(u8*, u64*, void*) { return 0; }
u16 MP_RecvReplies(u8*, u64, u16, void*) { return 0; }
int Net_SendPacket(u8*, int, void*) { return 0; }
int Net_RecvPacket(u8*, void*) { return 0; }

void Camera_Start(int, void*) {}
void Camera_Stop(int, void*) {}
void Camera_CaptureFrame(int, u32*, int, int, bool, void*) {}
void Mic_Start(void*) {}
void Mic_Stop(void*) {}
int Mic_ReadInput(s16*, int, void*) { return 0; }
AACDecoder* AAC_Init() { return nullptr; }
void AAC_DeInit(AACDecoder*) {}
bool AAC_Configure(AACDecoder*, int, int) { return false; }
bool AAC_DecodeFrame(AACDecoder*, const void*, int, void*, int) { return false; }
bool Addon_KeyDown(KeyType, void*) { return false; }
void Addon_RumbleStart(u32, void*) {}
void Addon_RumbleStop(void*) {}
float Addon_MotionQuery(MotionQueryType, void*) { return 0; }
}
