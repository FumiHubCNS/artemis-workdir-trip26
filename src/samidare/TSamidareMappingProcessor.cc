#include "TSamidareMappingProcessor.h"
#include "TSamidareMap.h"
#include "TSegmentedData.h"
#include "TCategorizedData.h"
#include "TRawDataObject.h"
ClassImp(art::TSamidareMappingProcessor)
art::TSamidareMappingProcessor::TSamidareMappingProcessor()
{
   RegisterInputCollection("InputCollection", "Segmented SAMIDARE data", fInputName, TString("segdata"),
                           &fInput, "art::TSegmentedData");
   RegisterOutputCollection("OutputCollection", "Categorized SAMIDARE data", fOutputName, TString("catdata"),
                            &fOutput, "art::TCategorizedData");
   RegisterProcessorParameter("MapConfig", "SAMIDARE map configuration (same as event store)",
                              fMapConfig, TString("conf/mapper.conf"));
}
void art::TSamidareMappingProcessor::Init(TEventCollection *)
{
   try {
      const samidare::TSamidareMap mapping(fMapConfig.Data());
      fChannels.clear();
      for (const auto &entry : mapping.channels) {
         const auto &[board, chip, channel] = entry.first;
         fChannels.emplace(std::make_tuple(mapping.Segment(board), chip, channel), entry.second);
      }
   } catch (const std::exception &error) { SetStateError(error.what()); }
}
void art::TSamidareMappingProcessor::Process()
{
   fOutput->Clear("C");
   for (int i = 0; i < (*fInput)->GetEntriesFast(); ++i) {
      auto *segment = static_cast<TObjArray *>((*fInput)->At(i));
      for (int j = 0; j < segment->GetEntriesFast(); ++j) {
         auto *raw = dynamic_cast<TRawDataObject *>(segment->At(j));
         if (!raw) continue;
         const auto found = fChannels.find({raw->GetSegID(), raw->GetGeo(), raw->GetCh()});
         if (found == fChannels.end()) continue;
         raw->SetCatInfo(found->second.first, found->second.second, 0);
         fOutput->Add(raw);
      }
   }
}
