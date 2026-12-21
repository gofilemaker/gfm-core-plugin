// gFM Core – Lizenzmodul: gemeinsame Teile von License.* und LicenseAdmin.* (Block 12, M3)
#pragma once

#include "engine/engine_client.h"

namespace gfm {

engine::Client& license_engine();       // die eine Lizenz-Engine des Plugins (license_module.cpp)
void register_license_admin_module();  // LicenseAdmin.* (license_admin.cpp), aus register_license_module()

}  // namespace gfm
