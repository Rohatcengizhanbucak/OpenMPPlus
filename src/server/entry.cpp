#include "component.hpp"

#include <sdk.hpp>

COMPONENT_ENTRY_POINT()
{
    return new omp_plus::server::OpenMPPlusComponent();
}
