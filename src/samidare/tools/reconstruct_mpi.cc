#include <mpi.h>
#include <filesystem>
#include <iostream>
#include <string>
#include <exception>

int chk_waveforms(const char *, const char *, unsigned, int, int);

// Independent captures only. No shared ROOT output, no MPI calls from ROOT.
int main(int argc, char **argv)
{
   MPI_Init(&argc, &argv);
   int rank = 0, size = 1, status = 0;
   MPI_Comm_rank(MPI_COMM_WORLD, &rank);
   MPI_Comm_size(MPI_COMM_WORLD, &size);
   if (argc < 4) {
      if (!rank) std::cerr << "usage: samidare-reconstruct-mpi OUTDIR BOARD_ID INPUT...\n";
      status = 1;
   } else {
      try {
         std::size_t used = 0;
         const auto board = std::stoul(argv[2], &used, 0);
         if (used != std::string(argv[2]).size() || board > 0xffff)
            throw std::runtime_error("invalid board ID");
         if (!std::filesystem::is_directory(argv[1])) throw std::runtime_error("output directory must exist");
         for (int i = 3 + rank; i < argc; i += size) {
            const auto name = std::to_string(i - 3) + "-" + std::filesystem::path(argv[i]).filename().string() + ".root";
            const auto output = (std::filesystem::path(argv[1]) / name).string();
            if (chk_waveforms(argv[i], output.c_str(), board, 0, 65536)) status = 1;
         }
      } catch (const std::exception &e) {
         std::cerr << "rank " << rank << ": " << e.what() << '\n'; status = 1;
      }
   }
   int global = 0;
   MPI_Allreduce(&status, &global, 1, MPI_INT, MPI_MAX, MPI_COMM_WORLD);
   MPI_Finalize();
   return global;
}
