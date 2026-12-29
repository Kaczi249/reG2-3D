// reG2-3D: laptops with two graphics chips start a program on the weak one unless its exe exports these variables (NVIDIA
// Optimus, AMD switchable graphics). OpenGL has no way to choose the chip itself, and the Vulkan 3D view follows the one
// OpenGL runs on (OrderDevices, vk3d.cpp). A choice made in Windows' graphics settings or the driver's panel wins.
#if defined(_WIN32)
extern "C"
{
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif
