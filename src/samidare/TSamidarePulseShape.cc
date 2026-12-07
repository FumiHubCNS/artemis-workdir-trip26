#include "TSamidarePulseShape.h"

#include <stdexcept>

ClassImp(art::TSamidarePulseShape)

void art::TSamidarePulseShape::Clear(Option_t *opt)
{
   TCatPulseShape::Clear(opt);
   fAcquisitionTimestamp = 0;
}

void art::TSamidarePulseShape::Copy(TObject &obj) const
{
   if (&obj == this) return;
   if (!dynamic_cast<TCatPulseShape *>(&obj))
      throw std::invalid_argument("TSamidarePulseShape::Copy: incompatible destination");
   TCatPulseShape::Copy(obj);
   // Existing processors may explicitly produce a base-class collection.
   auto *pulse = dynamic_cast<TSamidarePulseShape *>(&obj);
   if (!pulse) return;
   pulse->fAcquisitionTimestamp = fAcquisitionTimestamp;
   pulse->fNumMoment = fNumMoment;
   pulse->fMoment = fMoment;
}
