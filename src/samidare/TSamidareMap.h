#ifndef ART_TSAMIDAREMAP_H
#define ART_TSAMIDAREMAP_H
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>

namespace art::samidare {
inline std::uint64_t ParseBoardID(const std::string &text)
{
   if (text.empty() || text.size() > 10 || text.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
      throw std::invalid_argument("Invalid hexadecimal board ID: " + text);
   return std::stoull(text, nullptr, 16);
}
inline std::uint64_t BoardIDFromPath(const std::string &path)
{
   const auto stem = std::filesystem::path(path).stem().string();
   const auto split = stem.rfind('_');
   if (split == std::string::npos) throw std::invalid_argument("Expected filename ending in _<board_id>.bin: " + path);
   return ParseBoardID(stem.substr(split + 1));
}
struct TSamidareMap {
   using Key = std::tuple<std::uint64_t, int, int>;
   std::map<Key, std::pair<int, int>> channels;
   std::map<std::uint64_t, std::uint16_t> segments;
   explicit TSamidareMap(const std::string &config)
   {
      std::ifstream conf(config);
      if (!conf) throw std::runtime_error("Cannot open map config: " + config);
      std::set<std::pair<int, int>> pads;
      std::string line;
      while (std::getline(conf, line)) {
         std::istringstream entry(line.substr(0, line.find('#')));
         std::string path, extra;
         int types;
         if (!(entry >> path)) continue;
         if (!(entry >> types) || types != 1 || (entry >> extra))
            throw std::runtime_error("Expected map path and data type count 1: " + line);
         std::ifstream input(path);
         if (!input) throw std::runtime_error("Cannot open map: " + path);
         unsigned number = 0;
         while (std::getline(input, line)) {
            ++number;
            std::istringstream row(line.substr(0, line.find('#')));
            row >> std::ws;
            if (row.eof()) continue;
            int cat, pad, chip, ch;
            std::string board;
            if (!(row >> cat >> pad >> board >> chip >> ch) || (row >> extra) ||
                cat < 0 || pad < 0 || chip < 0 || chip >= 8 || ch < 0 || ch >= 32)
               throw std::runtime_error(path + ":" + std::to_string(number) + ": invalid map row");
            const auto id = ParseBoardID(board);
            if (!channels.emplace(Key{id, chip, ch}, std::make_pair(cat, pad)).second || !pads.emplace(cat, pad).second)
               throw std::runtime_error(path + ":" + std::to_string(number) + ": duplicate channel or pad");
            segments.emplace(id, 0);
         }
      }
      if (segments.empty() || segments.size() > 65535) throw std::runtime_error("Map must contain 1..65535 boards");
      unsigned next = 0;
      for (auto &board : segments) board.second = ++next;
   }
   std::uint16_t Segment(std::uint64_t board) const
   {
      const auto found = segments.find(board);
      if (found == segments.end()) throw std::runtime_error("Board ID missing from map: " + std::to_string(board));
      return found->second;
   }
};
}
#endif
