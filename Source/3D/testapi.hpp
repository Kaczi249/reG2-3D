// A command socket for driving the running game from a script.
//
// REG2_3D_API=<port> listens on 127.0.0.1 and takes one command per line, answering each with one line ("ok ..." or
// "err ..."). The transport knows nothing about the game: the frame code polls it once a frame (PortTestApi::Poll)
// and answers the commands itself, so a test script can teleport the player, move the camera and ask for a
// screenshot without the run being planned in advance through environment variables.
#pragma once

namespace PortTestApi
{
// Opens the listener on `port`. A second call is a no-op. True when the socket is up.
bool Start(int port);
// Runs every command waiting in the socket through `handler`, which writes the one-line answer. A handler that
// leaves the answer empty keeps the command open: the frame code answers it later with Reply (a screenshot is
// written at the end of the next composed frame).
void Poll(void (*handler)(const char* pCommand, char* pReply, int replySize));
// Answers the command being handled.
void Reply(const char* pReply);

// Asks the renderer to write the next composed frame to `pPath` (PNG). The command's answer waits for the file.
void RequestShot(const char* pPath);
// Called by the renderer when it composed a frame: copies the path asked for into `pPath` (empty when there is
// none) and forgets it.
void TakeShot(char* pPath, int size);
// Called by the renderer once the file is written: answers the waiting command.
void ShotDone(bool ok, const char* pPath);

// Asks the Vulkan backend to render the next 3D sky into `pPath` (the `vksky` command, docs-3d/VULKAN-3D.md): the
// same camera and sky values as the GL sky, so the two paths can be compared.
void RequestVkSky(const char* pPath);
void TakeVkSky(char* pPath, int size);
void VkSkyDone(bool ok, const char* pPath);

// `vkworld <path>` (docs-3d/VULKAN-3D.md, V1): the Vulkan world pass rendered from the next frame's camera, sky and
// lighting, and `glworld <path>`: the GL 3D target right after the world draw, the picture it is compared against.
void RequestVkWorld(const char* pPath);
void TakeVkWorld(char* pPath, int size);
void VkWorldDone(bool ok, const char* pPath);
void RequestGlWorld(const char* pPath);
void TakeGlWorld(char* pPath, int size);
void GlWorldDone(bool ok, const char* pPath);
// `vkmodels <path>` (V2): the Vulkan world + model pass over the next frame's models, and `glmodels <path>`: the GL
// 3D target right after the model draw. VkModelsPending is true from the request until the capture is taken.
void RequestVkModels(const char* pPath);
bool VkModelsPending();
void TakeVkModels(char* pPath, int size);
void VkModelsDone(bool ok, const char* pPath);
void RequestGlModels(const char* pPath);
// True while any GL 3D shot (glworld, glmodels, glpost) is waiting for its frame: the GL passes still have to run.
bool GlShotPending();
void TakeGlModels(char* pPath, int size);
void GlModelsDone(bool ok, const char* pPath);
// `vkreflect <path>`: the water reflection target rendered by Vulkan from the captured reflection pass.
void RequestVkReflect(const char* pPath);
bool VkReflectPending();
void TakeVkReflect(char* pPath, int size);
void VkReflectDone(bool ok, const char* pPath);
// `vkpost <path>` (V4): the Vulkan world + models + post pass over the next captured frame; `glpost <path>`: the GL
// post-processed picture (the game's target right after the post draw, before the HUD).
void RequestVkPost(const char* pPath);
bool VkPostPending();
void TakeVkPost(char* pPath, int size);
void VkPostDone(bool ok, const char* pPath);
void RequestGlPost(const char* pPath);
void TakeGlPost(char* pPath, int size);
void GlPostDone(bool ok, const char* pPath);
} // namespace PortTestApi
