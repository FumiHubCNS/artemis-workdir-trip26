void run(const char *file = "")
{
   if (TString(file).IsNull()) {
      printf("Please specify steering file\n");
      return ;
   }
   //gROOT->SetBatch();
   gROOT->ProcessLine(Form("add %s",file));
//   art::TLoopManager::Instance()->GetLoop()->Resume();
//   art::TLoopManager::Instance()->Suspend();
//
//   gApplication->Terminate();

/*
   std::string cmd = TString(file);
   gROOT->ProcessLine(cmd.c_str());
   std::cout << "Starting the loop... " << std::endl;
   art::TLoopManager::Instance()->GetLoop()->Resume();
*/
}
