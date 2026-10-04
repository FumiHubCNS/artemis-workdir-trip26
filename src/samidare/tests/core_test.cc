#include "TSamidareDecoderV1.h"
#include "TSamidareStreamParser.h"
#include "TSamidareWaveformBuilder.h"
#include "TSamidareEventBuilder.h"
#include "TSamidareStreamingEventBuilder.h"
#include <stdexcept>
#include <iostream>

using namespace art::samidare;
void check(bool value) { if (!value) throw std::runtime_error("check failed"); }

int main()
{
   // A valid payload containing the header marker must survive every split.
   std::vector<std::uint8_t> frame(60);
   frame[0]=frame[1]=frame[4]=frame[9]=0xaf;
   frame[5]=frame[8]=frame[13]=frame[56]=frame[57]=0xfa;
   frame[12]=0xff;
   frame[6]=0x12; frame[7]=0x34; frame[10]=0x56; frame[11]=0x78;
   frame[14]=0x9a; frame[15]=0xbc;
   frame[16]=frame[17]=0xaf;
   for (std::size_t split = 1; split < frame.size(); ++split) {
      TSamidareStreamParser parser;
      std::vector<std::uint8_t> raw;
      parser.Feed(frame.data(), split);
      check(parser.Pop(raw) == TSamidareStreamParser::EPopResult::kNeedMoreData);
      parser.Feed(frame.data()+split, frame.size()-split);
      check(parser.Pop(raw) == TSamidareStreamParser::EPopResult::kFrame);
      check(raw == frame && parser.DroppedBytes() == 0);
      TSamidareBlock decoded;
      check(TSamidareDecoderV1().Decode(raw.data(),raw.size(),decoded) == EDecodeStatus::kOk);
      check(decoded.timestamp == 0x123456789abcULL && decoded.adc[0] == 702);
   }
   TSamidareStreamParser parser;
   auto corrupt = frame; corrupt[56] = 0;
   parser.Feed(corrupt); parser.Feed(frame); parser.SetEndOfInput();
   std::vector<std::uint8_t> recovered;
   check(parser.Pop(recovered) == TSamidareStreamParser::EPopResult::kFrame);
   check(recovered == frame && parser.DroppedBytes() == 60);
   check(parser.Pop(recovered) == TSamidareStreamParser::EPopResult::kEndOfInput);

   TSamidareWaveformBuilder builder;
   auto push = [&](unsigned chip, unsigned sample, std::uint64_t time, unsigned board=42) {
      TSamidareBlock block; block.boardId=board; block.chip=chip; block.sample=sample;
      block.timestamp=time;
      for (unsigned ch=0; ch<32; ++ch) block.adc[ch]=100*sample+ch;
      builder.Push(block);
   };
   const auto t = 1ULL << 40;
   for (unsigned sample=0; sample<3; ++sample)
      for (unsigned chip=0; chip<4; ++chip) push(chip,sample,t+sample);
   push(0,0,t+100); // variable length: next trigger only one sample
   TWaveformGroup wave;
   check(builder.Pop(wave) && wave.quality==0 && wave.timestamps.front()==t);
   check(wave.adc[31] == std::vector<std::uint16_t>({31,131,231}));
   check(!builder.Pop(wave));
   push(0,0,t+200);
   check(builder.Pop(wave) && wave.timestamps.size()==1);
   push(0,2,t+199); push(0,2,t+201);
   push(1,3,t,99); // distinct board, missing start
   builder.Flush();
   unsigned count=0;
   while (builder.Pop(wave)) {
      ++count; check(wave.quality & kEndOfInput);
      if (wave.key.boardId==99) check(wave.quality & kMissingStart);
      else if(wave.key.chip==0)
         check((wave.quality & (kSampleDiscontinuity|kTimestampRegression)) ==
               (kSampleDiscontinuity|kTimestampRegression));
   }
   check(count==5);
   builder.Flush(); check(!builder.Pop(wave));
   builder.Reset();
   for (unsigned i=0;i<257;++i) push(0,1,t+i);
   check(builder.Pop(wave) && wave.timestamps.size()==256 && (wave.quality & kSafetyLimit));

   auto events=BuildEvents({{{42,2},t+100,2},{{42,0},t,0},{{42,1},t+2,1},{{42,3},t+4,3}},3);
   check(events.size()==3 && events[0].entries==std::vector<std::uint64_t>({0,1}));
   check(BuildEvents({{{42,0},t,0},{{42,0},t,1}},0).size()==2);
   check(BuildEvents({},0).empty());

   TSamidareStreamingEventBuilder streaming;
   TWaveformEvent event;
   auto observe = [&](unsigned chip, std::uint64_t time) {
      TSamidareBlock block; block.chip=chip; block.timestamp=time;
      streaming.Observe(block);
   };
   auto complete = [&](unsigned chip, std::uint64_t time) {
      TWaveformGroup group; group.key={42,static_cast<std::uint8_t>(chip)};
      group.timestamps={time}; group.sampleNumbers={0};
      for (auto &adc : group.adc) adc={123};
      streaming.Push(std::move(group));
   };
   streaming.Reset(3,0xf,100);
   // Chip 3 completes first even though chip 0 has the earliest start.
   for (unsigned chip=0; chip<4; ++chip) observe(chip,t+chip);
   complete(3,t+3); observe(3,t+100);
   check(!streaming.Pop(event));
   for (unsigned chip=0;chip<3;++chip) { complete(chip,t+chip); observe(chip,t+100); }
   check(streaming.Pop(event) && event.timestamp==t && event.chipMask==0xf);
   check(event.waveforms.size()==4 && event.waveforms.front().key.chip==0);
   // A missing trigger on chip 2 is known once its next start crosses the window.
   for (unsigned chip=0;chip<4;++chip) {
      if(chip!=2) complete(chip,t+100);
      observe(chip,t+200);
   }
   check(streaming.Pop(event) && event.chipMask==0xb && event.timestamp==t+100);
   streaming.Reset(3,0xf,100);
   complete(0,t); observe(0,t+100); // other chips never appeared
   check(!streaming.Pop(event));
   streaming.Finish(); check(streaming.Pop(event) && event.chipMask==1);
   check(!streaming.Pop(event));
   // Inclusive, anchored (non-transitive) window and duplicated chip.
   streaming.Reset(3,0xf,100);
   complete(0,t); complete(1,t+3); complete(2,t+6); streaming.Finish();
   check(streaming.Pop(event) && event.chipMask==3);
   check(streaming.Pop(event) && event.chipMask==4);
   streaming.Reset(3,1,100);
   complete(0,t); complete(0,t); streaming.Finish();
   check(streaming.Pop(event) && event.ambiguous);
   check(streaming.Pop(event) && event.ambiguous);
   streaming.Reset(0,1,1);
   complete(0,t);
   bool overflow=false, regression=false, unexpected=false;
   try { complete(0,t+1); } catch(const std::runtime_error &) { overflow=true; }
   observe(0,t);
   try { observe(0,t-1); } catch(const std::runtime_error &) { regression=true; }
   try { observe(1,t); } catch(const std::runtime_error &) { unexpected=true; }
   check(overflow && regression && unexpected);
   std::cout << "core tests passed\n";
}
