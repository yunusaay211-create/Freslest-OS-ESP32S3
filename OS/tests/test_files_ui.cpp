#define FRESLEST_FILES_HOST_TEST 1
#define FRESLEST_INTERNAL_ROOT testInternalRoot
static const char *testInternalRoot;
#define FMUI_RECORD_TEXT(r,s) tft.words.emplace_back(s)
#include "../freslest/src/freslest/app_files.cpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>
static void clear(){bBack.pressedEdge=bUp.pressedEdge=bDown.pressedEdge=bLeft.pressedEdge=bRight.pressedEdge=bOk.pressedEdge=bFire.pressedEdge=false;usbPointer.click=usbPointer.rightClick=false;}
static void click(int x,int y,bool right=false){clear();if(tft.width()==320){x=x*2/3;y=36+(y-44)*5/7;}usbPointer={x,y,true,false,!right,right};filesLoop(0);clear();}
int main(){
 assert(fmui::prepareAtlas());
 std::string mount=(std::filesystem::temp_directory_path()/"files_ui_XXXXXX").string();
 assert(mkdtemp(mount.data()));auto root=std::filesystem::path(mount);
 std::filesystem::create_directories(root/"games/nes");std::ofstream(root/"note.txt")<<"Keep this note";std::ofstream(root/"games/nes/TEST.NES")<<"NES data";testInternalRoot=mount.c_str();filesEnter();assert(view==DISKS);bOk.pressedEdge=true;filesLoop(0);clear();assert(view==LIST&&browser.count()==2);
 click(40,120,true);assert(view==ACTIONS&&selected==1);click(60,220);assert(view==DELETE_CONFIRM&&!confirmDelete);bOk.pressedEdge=true;filesLoop(0);clear();assert(view==LIST&&std::filesystem::exists(root/"note.txt"));
 click(40,120,true);click(60,220);bBack.pressedEdge=true;filesLoop(0);clear();assert(view==LIST&&std::filesystem::exists(root/"note.txt"));click(40,120);assert(view==TEXT&&!strcmp(preview,"Keep this note"));bBack.pressedEdge=true;filesLoop(0);clear();
 click(40,120,true);click(60,220);click(300,230);assert(view==LIST&&!std::filesystem::exists(root/"note.txt")&&std::filesystem::exists(root/"games/nes/TEST.NES"));click(40,90);assert(!strcmp(browser.path(),"/games"));bBack.pressedEdge=true;filesLoop(0);clear();assert(!strcmp(browser.path(),"/"));bBack.pressedEdge=true;filesLoop(0);clear();assert(view==DISKS);bBack.pressedEdge=true;filesLoop(0);clear();assert(entered==APP_APPS);
 auto usb=root/"usb",usb2=root/"usb2";std::filesystem::create_directories(usb/"docs");std::filesystem::create_directory(usb2);
 std::ofstream(usb/"docs/readme.txt")<<"USB text";std::ofstream(usb/"delete.txt")<<"Delete only USB";std::ofstream(usb2/"second.txt")<<"Second drive";
 std::string usbMount=usb.string(),secondMount=usb2.string();hostUsbRoot=usbMount.c_str();
 filesEnter();assert(view==DISKS&&!hostUsb.present());assert(std::find(tft.words.begin(),tft.words.end(),"E:  SD Card offline")!=tft.words.end());click(40,230);assert(view==DISKS&&!onSd&&!usbLocks);assert(std::find(tft.words.begin(),tft.words.end(),"D:  USB drive")!=tft.words.end());
 hostUsb.state=UsbStorageState::Ready;hostUsb.bytes=16*1024*1024;hostUsb.revision++;filesLoop(1);assert(view==DISKS&&hostUsb.present()&&!usbLocks);assert(std::find(tft.words.begin(),tft.words.end(),"D:  USB drive")!=tft.words.end());
 click(40,170);assert(onUsb&&view==LIST&&browser.count()==2&&!usbLocks);
 click(40,90);assert(!strcmp(browser.path(),"/docs"));click(40,90);assert(view==TEXT&&!strcmp(preview,"USB text"));
 // Removal while previewing a file discards cached entries and returns to Disks.
 hostUsb.state=UsbStorageState::Absent;hostUsb.revision++;filesLoop(2);assert(view==DISKS&&!browser.count()&&!usbLocks);assert(std::find(tft.words.begin(),tft.words.end(),"D:  USB drive")!=tft.words.end());
 hostUsbRoot=secondMount.c_str();hostUsb.state=UsbStorageState::Ready;hostUsb.revision++;filesLoop(3);click(40,170);assert(!strcmp(browser.path(),"/")&&browser.count()==1);click(40,90);assert(!strcmp(preview,"Second drive"));
 hostUsbRoot=usbMount.c_str();hostUsb.revision++;filesLoop(4);assert(view==DISKS);click(40,170);
 click(40,120,true);click(60,220);assert(view==DELETE_CONFIRM&&!confirmDelete);click(300,230);
 assert(!std::filesystem::exists(usb/"delete.txt")&&std::filesystem::exists(root/"games/nes/TEST.NES")&&!usbLocks);
 bBack.pressedEdge=true;filesLoop(5);clear();assert(view==DISKS);bFire.pressedEdge=true;filesLoop(6);clear();assert(ejects==1);filesLoop(7);assert(view==DISKS);
 disk=1;bOk.pressedEdge=true;filesLoop(8);clear();assert(retries==1&&view==DISKS);
 hostUsb.state=UsbStorageState::Error;hostUsb.revision++;filesLoop(9);bOk.pressedEdge=true;filesLoop(10);clear();assert(retries==2&&view==DISKS);
 hostPC=true;hostUsb.state=UsbStorageState::Disabled;hostUsb.revision++;filesLoop(11);bFire.pressedEdge=true;filesLoop(12);clear();assert(!hostPC&&modeSwitches==1);
 tft.w=480;desktopClient=true;filesEnter();
 assert(std::find(tft.words.begin(),tft.words.end(),"Internal")!=tft.words.end());
 click(18,55);assert(view==LIST&&browser.count());
 click(27,88);assert(view==DISKS);
 click(18,55);click(25,125);assert(view==LIST&&!strcmp(browser.path(),"/games"));
 // The UI can leave during a read. A replaced disk must never receive the old request.
 filesEnter();hostUsb.state=UsbStorageState::Ready;++hostUsb.revision;filesLoop(20);
 deferFileWork=true;click(210,58);assert(filesBusy()&&queuedFileWork&&!usbLocks);
 filesEnter();assert(view==DISKS);hostUsbRoot=secondMount.c_str();++hostUsb.revision;
 queuedFileWork(nullptr);filesLoop(21);assert(!filesBusy()&&view==DISKS&&!usbLocks&&!browser.count());
 deferFileWork=false;fileHeadroom=false;click(18,55);assert(!filesBusy()&&view==ERROR_VIEW);
 fileHeadroom=true;
 testSd=true;sdRoot=secondMount.c_str();filesEnter();click(115,54);assert(onSd&&!onUsb&&view==LIST&&browser.count()==1);
 click(25,125);assert(view==TEXT&&!strcmp(preview,"Second drive"));
 testSd=false;filesLoop(2000);assert(view==DISKS&&!onSd&&disk==2); // keep the removed card selected for rescan
 // Drive the real action grid, including paste and mkdir inside empty directories.
 testSd=true;hostUsbRoot=usbMount.c_str();hostUsb.state=UsbStorageState::Ready;hostUsb.revision++;
 filesEnter();click(115,54);assert(onSd&&view==LIST);
 auto grid=[&](unsigned i){bFire.pressedEdge=true;filesLoop(5000);clear();assert(view==ACTIONS);click(ax(i)+10,ay(i)+12);};
 grid(Copy);assert(view==LIST&&clip.source[0]);
 click(215,54);assert(onUsb&&view==LIST);grid(Paste);
 assert(view==LIST&&std::filesystem::exists(usb/"second.txt")&&!usbLocks);
 testTyped="new folder";grid(NewFolder);filesLoop(5001);assert(std::filesystem::is_directory(usb/"new folder"));
 click(172,125);assert(!strcmp(browser.path(),"/new folder")&&!browser.count());
 testTyped="alt";grid(NewFolder);filesLoop(5002);assert(std::filesystem::is_directory(usb/"new folder/alt"));
 testTyped="Klasör";grid(Rename);filesLoop(5003);assert(std::filesystem::is_directory(usb/"new folder/Klasör"));
 testTyped="../wrong";grid(NewFolder);filesLoop(5004);assert(view==ERROR_VIEW&&!std::filesystem::exists(usb/"wrong"));
 filesEnter();click(115,54);grid(Move);click(215,54);click(172,125);grid(Paste);
 assert(!std::filesystem::exists(usb2/"second.txt")&&std::filesystem::exists(usb/"new folder/second.txt"));
 filesEnter();click(215,54);click(172,125);selected=1;grid(Copy);
 click(115,54);hostUsb.revision++;filesLoop(5005);grid(Paste);
 assert(view==ERROR_VIEW&&!std::filesystem::exists(usb2/"second.txt"));
 tft.w=320;filesEnter();click(18,55);assert(view==LIST);click(25,125);assert(view==LIST);

 auto big=root/"large";std::filesystem::create_directory(big);for(int i=0;i<311;++i)std::ofstream(big/("file"+std::to_string(i)))<<i;
 std::string path=big.string();FileBrowser batch(path.c_str());assert(batch.refresh());
 unsigned seen=batch.count();while(batch.hasNextBatch()){assert(batch.changeBatch(true));seen+=batch.count();}
 assert(seen==311&&batch.offset()==256);assert(batch.changeBatch(false)&&batch.offset()==128);
 std::filesystem::remove_all(root);
 puts("PASS: actual Files UI C:/D: Disks, USB folders/text, hot removal during preview, replaced-drive root reset, USB-only confirmed delete, retry/eject/PC-role switch, internal ROM preservation and lock release; original actions/cancel/parent behavior");
}
