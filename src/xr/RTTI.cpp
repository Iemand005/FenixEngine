#include "IXRDevice.hpp"
#include <typeinfo>

// Force the typeinfo for fe::xr::IXRDevice to be kept by the linker.
// Using volatile to prevent the compiler from optimizing away the variable.
volatile const std::type_info* const rtti_ixr_device_keeper = &typeid(fe::xr::IXRDevice);