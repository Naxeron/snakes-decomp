#ifndef SNAKES_IAT_TABLE_H
#define SNAKES_IAT_TABLE_H

#define IAT_COUNT 598

typedef struct IatEntry { const char *dll; int ordinal; const char *name; } IatEntry;
static const IatEntry g_iat_table[IAT_COUNT] = {
  { "APPARC", 3, "CApaApplication::AppFullName() const" }, /* 0 */
  { "APPARC", 6, "CApaDocument::Capability() const" }, /* 1 */
  { "APPARC", 27, "CApaDocument::GlassPictureL()" }, /* 2 */
  { "APPARC", 71, "CApaDocument::ValidatePasswordL() const" }, /* 3 */
  { "ARENAFOUNDATION", 4, "UNKNOWN::ARENAFOUNDATION@4" }, /* 4 */
  { "ARENAFOUNDATION", 5, "UNKNOWN::ARENAFOUNDATION@5" }, /* 5 */
  { "ARENAFOUNDATION", 6, "UNKNOWN::ARENAFOUNDATION@6" }, /* 6 */
  { "ARENAFOUNDATION", 10, "UNKNOWN::ARENAFOUNDATION@10" }, /* 7 */
  { "ARENAFOUNDATION", 11, "UNKNOWN::ARENAFOUNDATION@11" }, /* 8 */
  { "ARENAFOUNDATION", 12, "UNKNOWN::ARENAFOUNDATION@12" }, /* 9 */
  { "ARENAFOUNDATION", 20, "UNKNOWN::ARENAFOUNDATION@20" }, /* 10 */
  { "ARENAFOUNDATION", 21, "UNKNOWN::ARENAFOUNDATION@21" }, /* 11 */
  { "ARENAFOUNDATION", 29, "UNKNOWN::ARENAFOUNDATION@29" }, /* 12 */
  { "ARENAFOUNDATION", 30, "UNKNOWN::ARENAFOUNDATION@30" }, /* 13 */
  { "ARENAFOUNDATION", 36, "UNKNOWN::ARENAFOUNDATION@36" }, /* 14 */
  { "ARENAFOUNDATION", 38, "UNKNOWN::ARENAFOUNDATION@38" }, /* 15 */
  { "ARENAFOUNDATION", 40, "UNKNOWN::ARENAFOUNDATION@40" }, /* 16 */
  { "ARENAFOUNDATION", 41, "UNKNOWN::ARENAFOUNDATION@41" }, /* 17 */
  { "ARENAFOUNDATION", 43, "UNKNOWN::ARENAFOUNDATION@43" }, /* 18 */
  { "AVKON", 63, "CAknAppUi::BaseConstructL(int)" }, /* 19 */
  { "AVKON", 750, "CAknAppUi::HandleError(int, const SExtendedError &, TDes16 &, TDes16 &)" }, /* 20 */
  { "AVKON", 757, "CAknAppUi::HandleForegroundEventL(int)" }, /* 21 */
  { "AVKON", 802, "CAknAppUi::HandleStatusPaneSizeChange()" }, /* 22 */
  { "AVKON", 803, "CAknAppUi::HandleSystemEventL(const TWsEvent &)" }, /* 23 */
  { "AVKON", 805, "CAknAppUi::HandleViewDeactivation(const TVwsViewId &, const TVwsViewId &)" }, /* 24 */
  { "AVKON", 808, "CAknAppUi::HandleWsEventL(const TWsEvent &, CCoeControl *)" }, /* 25 */
  { "AVKON", 874, "CAknAppUi::KeySounds()" }, /* 26 */
  { "AVKON", 875, "LatinBold12()" }, /* 27 */
  { "AVKON", 878, "LatinBold19()" }, /* 28 */
  { "AVKON", 880, "LatinPlain12()" }, /* 29 */
  { "AVKON", 1206, "CAknApplication::OpenIniFileLC(RFs &) const" }, /* 30 */
  { "AVKON", 1213, "CAknKeySoundSystem::PopContext()" }, /* 31 */
  { "AVKON", 1234, "CAknApplication::PreDocConstructL()" }, /* 32 */
  { "AVKON", 1254, "CAknAppUi::PrepareToExit()" }, /* 33 */
  { "AVKON", 1267, "CAknAppUi::ProcessCommandL(int)" }, /* 34 */
  { "AVKON", 1272, "CAknKeySoundSystem::PushContextL(int)" }, /* 35 */
  { "AVKON", 1348, "CAknAppUi::Reserved_MtsmObject()" }, /* 36 */
  { "AVKON", 1352, "CAknAppUi::Reserved_MtsmPosition()" }, /* 37 */
  { "AVKON", 1529, "CAknAppUi::SetKeyBlockMode(TAknKeyBlockMode)" }, /* 38 */
  { "AVKON", 2048, "CAknAppUi::~CAknAppUi()" }, /* 39 */
  { "BAFL", 3, "RResourceFile::AllocReadLC(int) const" }, /* 40 */
  { "BAFL", 7, "CDesC16Array::AppendL(const TDesC16 &)" }, /* 41 */
  { "BAFL", 12, "RResourceFile::Close()" }, /* 42 */
  { "BAFL", 14, "RResourceFile::ConfirmSignatureL(int)" }, /* 43 */
  { "BAFL", 83, "BaflUtils::NearestLanguageFile(const RFs &, TBuf<256> &)" }, /* 44 */
  { "BAFL", 92, "RResourceFile::OpenL(RFs &, const TDesC16 &)" }, /* 45 */
  { "BAFL", 100, "TResourceReader::ReadHBufC16L()" }, /* 46 */
  { "BAFL", 126, "TResourceReader::SetBuffer(const TDesC8 *)" }, /* 47 */
  { "BAFL", 158, "RResourceFile::RResourceFile()" }, /* 48 */
  { "BAFL", 166, "CDesC16ArrayFlat::CDesC16ArrayFlat(int)" }, /* 49 */
  { "BITGDI", 23, "CFbsDevice::CreateContext(CFbsBitGc *&)" }, /* 50 */
  { "BITGDI", 86, "CFbsBitmapDevice::NewL(CFbsBitmap *)" }, /* 51 */
  { "BITGDI", 111, "CFbsBitGc::SetClippingRegion(const TRegion *)" }, /* 52 */
  { "BITGDI", 112, "CFbsBitGc::SetDitherOrigin(const TPoint &)" }, /* 53 */
  { "BITGDI", 120, "CFbsBitGc::SetShadowMode(int)" }, /* 54 */
  { "BITGDI", 123, "CFbsBitGc::SetUserDisplayMode(TDisplayMode)" }, /* 55 */
  { "BITGDI", 136, "CFbsScreenDevice::Update()" }, /* 56 */
  { "BLUETOOTH", 2, "TBTSockAddr::SetBTAddr(const TBTDevAddr &)" }, /* 57 */
  { "BLUETOOTH", 9, "TBTSockAddr::TBTSockAddr()" }, /* 58 */
  { "BLUETOOTH", 13, "TRfcommSockAddr::TRfcommSockAddr()" }, /* 59 */
  { "BLUETOOTH", 16, "TBTSockAddr::BTAddr() const" }, /* 60 */
  { "BLUETOOTH", 23, "TUUID::TUUID(unsigned long)" }, /* 61 */
  { "BTEXTNOTIFIERS", 1, "TBTDeviceSelectionParams::TBTDeviceSelectionParams()" }, /* 62 */
  { "BTEXTNOTIFIERS", 4, "TBTDeviceResponseParams::DeviceName() const" }, /* 63 */
  { "BTEXTNOTIFIERS", 5, "TBTDeviceResponseParams::IsValidBDAddr() const" }, /* 64 */
  { "BTEXTNOTIFIERS", 10, "TBTDeviceResponseParams::SetDeviceAddress(const TBTDevAddr &)" }, /* 65 */
  { "BTEXTNOTIFIERS", 13, "TBTDeviceResponseParams::SetDeviceName(const TDesC16 &)" }, /* 66 */
  { "BTEXTNOTIFIERS", 14, "TBTDeviceSelectionParams::SetUUID(const TUUID &)" }, /* 67 */
  { "BTEXTNOTIFIERS", 16, "TBTDeviceResponseParams::TBTDeviceResponseParams()" }, /* 68 */
  { "BTEXTNOTIFIERS", 17, "TBTDeviceResponseParams::BDAddr() const" }, /* 69 */
  { "CONE", 3, "CCoeControl::ActivateL()" }, /* 70 */
  { "CONE", 12, "CCoeAppUi::AddToStackL(CCoeControl *, int, int)" }, /* 71 */
  { "CONE", 15, "CCoeEnv::AllocReadResourceAsDes16LC(int) const" }, /* 72 */
  { "CONE", 28, "CCoeControl::ComponentControl(int) const" }, /* 73 */
  { "CONE", 29, "CCoeControl::ConstructFromResourceL(TResourceReader &)" }, /* 74 */
  { "CONE", 33, "CCoeControl::CountComponentControls() const" }, /* 75 */
  { "CONE", 40, "CCoeControl::CreateWindowL()" }, /* 76 */
  { "CONE", 53, "CCoeControl::DrawNow() const" }, /* 77 */
  { "CONE", 54, "CCoeControl::Draw(const TRect &) const" }, /* 78 */
  { "CONE", 66, "CCoeControl::FocusChanged(TDrawNow)" }, /* 79 */
  { "CONE", 72, "CCoeControl::GetColorUseListL(CArrayFix<TCoeColorUse> &) const" }, /* 80 */
  { "CONE", 74, "CCoeControl::GetHelpContext(TCoeHelpContext &) const" }, /* 81 */
  { "CONE", 82, "CCoeAppUi::HandleKeyEventL(const TKeyEvent &, TEventCode)" }, /* 82 */
  { "CONE", 84, "CCoeControl::HandlePointerBufferReadyL()" }, /* 83 */
  { "CONE", 85, "CCoeControl::HandlePointerEventL(const TPointerEvent &)" }, /* 84 */
  { "CONE", 87, "CCoeControl::HandleResourceChange(int)" }, /* 85 */
  { "CONE", 90, "CCoeAppUi::HandleSwitchOnEventL(CCoeControl *)" }, /* 86 */
  { "CONE", 95, "CCoeControl::HasBorder() const" }, /* 87 */
  { "CONE", 96, "CCoeAppUi::HelpContextL() const" }, /* 88 */
  { "CONE", 100, "CCoeControl::InputCapabilities() const" }, /* 89 */
  { "CONE", 101, "CCoeAppUi::InputCapabilities() const" }, /* 90 */
  { "CONE", 138, "CCoeControl::MakeVisible(int)" }, /* 91 */
  { "CONE", 139, "CCoeControl::MinimumSize()" }, /* 92 */
  { "CONE", 143, "CCoeControl::OfferKeyEventL(const TKeyEvent &, TEventCode)" }, /* 93 */
  { "CONE", 147, "CCoeControl::PositionChanged()" }, /* 94 */
  { "CONE", 153, "CCoeControl::PrepareForFocusLossL()" }, /* 95 */
  { "CONE", 167, "CCoeAppUi::RemoveFromStack(CCoeControl *)" }, /* 96 */
  { "CONE", 173, "CCoeControl::WriteInternalStateL(RWriteStream &) const" }, /* 97 */
  { "CONE", 177, "CCoeControl::Reserved_2()" }, /* 98 */
  { "CONE", 185, "CCoeControl::SetAdjacent(int)" }, /* 99 */
  { "CONE", 187, "CCoeAppUi::SetAndDrawFocus(int)" }, /* 100 */
  { "CONE", 197, "CCoeControl::SetContainerWindowL(const CCoeControl &)" }, /* 101 */
  { "CONE", 200, "CCoeControl::SetDimmed(int)" }, /* 102 */
  { "CONE", 201, "CCoeControl::SetExtentToWholeScreen()" }, /* 103 */
  { "CONE", 203, "CCoeControl::SetFocus(int, TDrawNow)" }, /* 104 */
  { "CONE", 208, "CCoeControl::SetNeighbor(CCoeControl *)" }, /* 105 */
  { "CONE", 214, "CCoeControl::SetRect(const TRect &)" }, /* 106 */
  { "CONE", 221, "CCoeControl::SizeChanged()" }, /* 107 */
  { "CONE", 223, "CCoeEnv::Static()" }, /* 108 */
  { "CONE", 231, "CCoeControl::Window() const" }, /* 109 */
  { "CONE", 232, "CCoeControl::~CCoeControl()" }, /* 110 */
  { "CONE", 236, "CCoeControl::CCoeControl()" }, /* 111 */
  { "CONE", 255, "MCoeMessageObserver::MCoeMessageObserver_Reserved_1()" }, /* 112 */
  { "CONE", 256, "MCoeMessageObserver::MCoeMessageObserver_Reserved_2()" }, /* 113 */
  { "CONE", 271, "CCoeStatic::~CCoeStatic()" }, /* 114 */
  { "CONE", 272, "CCoeEnv::Static(TUid)" }, /* 115 */
  { "CONE", 273, "CCoeStatic::CCoeStatic(TUid, CCoeStatic::TScope)" }, /* 116 */
  { "CONE", 276, "CCoeControl::PrepareForFocusGainL()" }, /* 117 */
  { "CONE", 292, "MCoeViewDeactivationObserver::MCoeViewDeactivationObserver_Reserved_1()" }, /* 118 */
  { "CONE", 293, "MCoeViewDeactivationObserver::MCoeViewDeactivationObserver_Reserved_2()" }, /* 119 */
  { "CONE", 312, "CCoeControl::MopNext()" }, /* 120 */
  { "CONE", 314, "CCoeControl::MopSupplyObject(TTypeUid)" }, /* 121 */
  { "EFSRV", 1, "CDir::operator[](int) const" }, /* 122 */
  { "EFSRV", 3, "TParseBase::AddDir(const TDesC16 &)" }, /* 123 */
  { "EFSRV", 15, "RFsBase::Close()" }, /* 124 */
  { "EFSRV", 18, "RFs::Connect(int)" }, /* 125 */
  { "EFSRV", 21, "CFileMan::Copy(const TDesC16 &, const TDesC16 &, unsigned int)" }, /* 126 */
  { "EFSRV", 24, "CDir::Count() const" }, /* 127 */
  { "EFSRV", 25, "RFile::Create(RFs &, const TDesC16 &, unsigned int)" }, /* 128 */
  { "EFSRV", 28, "RFs::DefaultPath(TDes16 &) const" }, /* 129 */
  { "EFSRV", 29, "RFs::Delete(const TDesC16 &)" }, /* 130 */
  { "EFSRV", 33, "TParseBase::DriveAndPath() const" }, /* 131 */
  { "EFSRV", 34, "RFs::DriveList(TBuf8<26> &) const" }, /* 132 */
  { "EFSRV", 39, "RFs::Entry(const TDesC16 &, TEntry &) const" }, /* 133 */
  { "EFSRV", 46, "TFindFile::FindWildByDir(const TDesC16 &, const TDesC16 &, CDir *&)" }, /* 134 */
  { "EFSRV", 51, "TParseBase::FullName() const" }, /* 135 */
  { "EFSRV", 78, "RFs::IsValidDrive(int)" }, /* 136 */
  { "EFSRV", 85, "RFs::MkDirAll(const TDesC16 &)" }, /* 137 */
  { "EFSRV", 92, "TParseBase::NameAndExt() const" }, /* 138 */
  { "EFSRV", 102, "TParseBase::Name() const" }, /* 139 */
  { "EFSRV", 106, "CFileMan::NewL(RFs &)" }, /* 140 */
  { "EFSRV", 121, "RFile::Open(RFs &, const TDesC16 &, unsigned int)" }, /* 141 */
  { "EFSRV", 127, "TParseBase::Path() const" }, /* 142 */
  { "EFSRV", 128, "TParseBase::PopDir()" }, /* 143 */
  { "EFSRV", 136, "RFile::Read(TDes8 &) const" }, /* 144 */
  { "EFSRV", 138, "RFile::Read(TDes8 &, int) const" }, /* 145 */
  { "EFSRV", 140, "RFile::Read(int, TDes8 &) const" }, /* 146 */
  { "EFSRV", 155, "RFs::RmDir(const TDesC16 &)" }, /* 147 */
  { "EFSRV", 162, "RFile::Seek(TSeek, int &) const" }, /* 148 */
  { "EFSRV", 183, "TParse::Set(const TDesC16 &, const TDesC16 *, const TDesC16 *)" }, /* 149 */
  { "EFSRV", 185, "RFile::Size(int &) const" }, /* 150 */
  { "EFSRV", 193, "RFs::Volume(TVolumeInfo &, int) const" }, /* 151 */
  { "EFSRV", 194, "RFile::Write(const TDesC8 &)" }, /* 152 */
  { "EFSRV", 198, "RFile::Write(int, const TDesC8 &)" }, /* 153 */
  { "EFSRV", 212, "TVolumeInfo::TVolumeInfo()" }, /* 154 */
  { "EFSRV", 217, "TFindFile::TFindFile(RFs &)" }, /* 155 */
  { "EFSRV", 227, "TEntry::TEntry()" }, /* 156 */
  { "EFSRV", 230, "TParse::TParse()" }, /* 157 */
  { "EGUL", 85, "TMargins8::TMargins8()" }, /* 158 */
  { "EIKCOCTL", 5, "CEikEdwin::ActivateL()" }, /* 159 */
  { "EIKCOCTL", 74, "CEikEdwin::CancelFepTransaction()" }, /* 160 */
  { "EIKCOCTL", 78, "CEikEdwin::CcpuCanCopy() const" }, /* 161 */
  { "EIKCOCTL", 79, "CEikEdwin::CcpuCanCut() const" }, /* 162 */
  { "EIKCOCTL", 80, "CEikEdwin::CcpuCanPaste() const" }, /* 163 */
  { "EIKCOCTL", 81, "CEikEdwin::CcpuCanUndo() const" }, /* 164 */
  { "EIKCOCTL", 82, "CEikEdwin::CcpuCopyL()" }, /* 165 */
  { "EIKCOCTL", 83, "CEikEdwin::CcpuCutL()" }, /* 166 */
  { "EIKCOCTL", 84, "CEikEdwin::CcpuIsFocused() const" }, /* 167 */
  { "EIKCOCTL", 85, "CEikEdwin::CcpuPasteL()" }, /* 168 */
  { "EIKCOCTL", 87, "CEikEdwin::CcpuUndoL()" }, /* 169 */
  { "EIKCOCTL", 124, "CEikEdwin::ComponentControl(int) const" }, /* 170 */
  { "EIKCOCTL", 139, "CEikEdwin::ConstructFromResourceL(TResourceReader &)" }, /* 171 */
  { "EIKCOCTL", 171, "CEikEdwin::ConstructL(int, int, int, int)" }, /* 172 */
  { "EIKCOCTL", 185, "CEikEdwin::CopyDocumentContentL(CGlobalText &, CGlobalText &)" }, /* 173 */
  { "EIKCOCTL", 196, "CEikEdwin::CountComponentControls() const" }, /* 174 */
  { "EIKCOCTL", 200, "CEikEdwin::CreateCustomDrawL()" }, /* 175 */
  { "EIKCOCTL", 227, "CEikEdwin::CursorPos() const" }, /* 176 */
  { "EIKCOCTL", 290, "CEikEdwin::Draw(const TRect &) const" }, /* 177 */
  { "EIKCOCTL", 295, "CEikEdwin::EditObserver(int, int)" }, /* 178 */
  { "EIKCOCTL", 297, "CEikEdwin::EnableCcpuSupportL(int)" }, /* 179 */
  { "EIKCOCTL", 307, "CEikEdwin::FocusChanged(TDrawNow)" }, /* 180 */
  { "EIKCOCTL", 333, "CEikEdwin::GetColorUseListL(CArrayFix<TCoeColorUse> &) const" }, /* 181 */
  { "EIKCOCTL", 339, "CEikEdwin::GetTextInHBufL() const" }, /* 182 */
  { "EIKCOCTL", 340, "CEikEdwin::GetText(TDes16 &) const" }, /* 183 */
  { "EIKCOCTL", 363, "CEikEdwin::HandlePointerEventL(const TPointerEvent &)" }, /* 184 */
  { "EIKCOCTL", 382, "CEikEdwin::HandleResourceChange(int)" }, /* 185 */
  { "EIKCOCTL", 388, "CEikEdwin::HandleScrollEventL(CEikScrollBar *, TEikScrollEvent)" }, /* 186 */
  { "EIKCOCTL", 393, "CEikEdwin::HandleTextPastedL(int, int &)" }, /* 187 */
  { "EIKCOCTL", 396, "CEikBorderedControl::HasBorder() const" }, /* 188 */
  { "EIKCOCTL", 418, "CEikEdwin::InputCapabilities() const" }, /* 189 */
  { "EIKCOCTL", 473, "CEikEdwin::LineCursorWidth() const" }, /* 190 */
  { "EIKCOCTL", 519, "CEikEdwin::MinimumSize()" }, /* 191 */
  { "EIKCOCTL", 551, "CEikEdwin::NotifyInvalidOperationOnReadOnlyL()" }, /* 192 */
  { "EIKCOCTL", 572, "CEikEdwin::OfferKeyEventL(const TKeyEvent &, TEventCode)" }, /* 193 */
  { "EIKCOCTL", 574, "CEikEdwin::OnReformatL(const CTextView *)" }, /* 194 */
  { "EIKCOCTL", 648, "CEikEdwin::Reserved_2()" }, /* 195 */
  { "EIKCOCTL", 656, "CEikEdwin::Reserved_3()" }, /* 196 */
  { "EIKCOCTL", 691, "CEikEdwin::SelectAllL()" }, /* 197 */
  { "EIKCOCTL", 704, "CEikBorderedControl::SetAdjacent(int)" }, /* 198 */
  { "EIKCOCTL", 711, "CEikEdwin::SetAknEditorFlags(int)" }, /* 199 */
  { "EIKCOCTL", 712, "CEikEdwin::SetAknEditorInputMode(int)" }, /* 200 */
  { "EIKCOCTL", 715, "CEikEdwin::SetAknEditorSpecialCharacterTable(int)" }, /* 201 */
  { "EIKCOCTL", 736, "CEikEdwin::SetBorderViewMargins(TMargins8)" }, /* 202 */
  { "EIKCOCTL", 737, "CEikBorderedControl::SetBorder(TGulBorder::TBorderType)" }, /* 203 */
  { "EIKCOCTL", 765, "CEikEdwin::SetContainerWindowL(const CCoeControl &)" }, /* 204 */
  { "EIKCOCTL", 779, "CEikEdwin::SetCursorPosL(int, int)" }, /* 205 */
  { "EIKCOCTL", 795, "CEikEdwin::SetDimmed(int)" }, /* 206 */
  { "EIKCOCTL", 803, "CEikEdwin::SetEdwinObserver(MEikEdwinObserver *)" }, /* 207 */
  { "EIKCOCTL", 934, "CEikEdwin::SetSelectionL(int, int)" }, /* 208 */
  { "EIKCOCTL", 948, "CEikEdwin::SetTextL(const TDesC16 *)" }, /* 209 */
  { "EIKCOCTL", 950, "CEikEdwin::SetTextLimit(int)" }, /* 210 */
  { "EIKCOCTL", 989, "CEikEdwin::SizeChanged()" }, /* 211 */
  { "EIKCOCTL", 1082, "CEikEdwin::WriteInternalStateL(RWriteStream &) const" }, /* 212 */
  { "EIKCOCTL", 1132, "CEikEdwin::~CEikEdwin()" }, /* 213 */
  { "EIKCOCTL", 1188, "CEikEdwin::CEikEdwin()" }, /* 214 */
  { "EIKCORE", 10, "CEikonEnv::AlertWin(const TDesC16 &, const TDesC16 &)" }, /* 215 */
  { "EIKCORE", 17, "CEikAppUi::Application() const" }, /* 216 */
  { "EIKCORE", 20, "CEikApplication::BitmapStoreName() const" }, /* 217 */
  { "EIKCORE", 30, "CEikApplication::Capability(TDes8 &) const" }, /* 218 */
  { "EIKCORE", 31, "MEikMenuObserver::CheckHotKeyNotDimmedL(int)" }, /* 219 */
  { "EIKCORE", 40, "CEikAppUi::ConstructL()" }, /* 220 */
  { "EIKCORE", 48, "MEikCommandObserver::CreateCustomCommandControlL(int)" }, /* 221 */
  { "EIKCORE", 49, "CEikApplication::CreateDocumentL(CApaProcess *)" }, /* 222 */
  { "EIKCORE", 51, "CEikAppUi::CreateFileL(const TDesC16 &)" }, /* 223 */
  { "EIKCORE", 52, "CEikDocument::CreateFileStoreLC(RFs &, const TDesC16 &)" }, /* 224 */
  { "EIKCORE", 64, "MEikMenuObserver::DynInitMenuBarL(int, CEikMenuBar *)" }, /* 225 */
  { "EIKCORE", 65, "MEikMenuObserver::DynInitMenuPaneL(int, CEikMenuPane *)" }, /* 226 */
  { "EIKCORE", 66, "CEikDocument::EditL(MApaEmbeddedDocObserver *, int)" }, /* 227 */
  { "EIKCORE", 67, "CEikAppUi::Exit()" }, /* 228 */
  { "EIKCORE", 68, "CEikDocument::ExternalizeL(RWriteStream &) const" }, /* 229 */
  { "EIKCORE", 71, "CEikApplication::GetDefaultDocumentFileName(TBuf<256> &) const" }, /* 230 */
  { "EIKCORE", 74, "CEikAppUi::HandleApplicationSpecificEventL(int, const TWsEvent &)" }, /* 231 */
  { "EIKCORE", 75, "MEikMenuObserver::HandleAttemptDimmedSelectionL(int)" }, /* 232 */
  { "EIKCORE", 76, "CEikAppUi::HandleCommandL(int)" }, /* 233 */
  { "EIKCORE", 80, "CEikAppUi::HandleMessageL(unsigned long, TUid, const TDesC8 &)" }, /* 234 */
  { "EIKCORE", 81, "CEikAppUi::HandleModelChangeL()" }, /* 235 */
  { "EIKCORE", 82, "CEikAppUi::HandleResourceChangeL(int)" }, /* 236 */
  { "EIKCORE", 84, "CEikAppUi::HandleSideBarMenuL(int, const TPoint &, int, const CEikHotKeyTable *)" }, /* 237 */
  { "EIKCORE", 86, "CEikDocument::HasChanged() const" }, /* 238 */
  { "EIKCORE", 100, "CEikDocument::IsEmpty() const" }, /* 239 */
  { "EIKCORE", 116, "CEikDocument::NewDocumentL()" }, /* 240 */
  { "EIKCORE", 121, "MEikMenuObserver::OfferKeyToAppL(const TKeyEvent &, TEventCode)" }, /* 241 */
  { "EIKCORE", 122, "CEikApplication::OpenAppInfoFileLC() const" }, /* 242 */
  { "EIKCORE", 123, "CEikDocument::OpenFileL(int, const TDesC16 &, RFs &)" }, /* 243 */
  { "EIKCORE", 124, "CEikAppUi::OpenFileL(const TDesC16 &)" }, /* 244 */
  { "EIKCORE", 130, "CEikDocument::PrintL(const CStreamStore &)" }, /* 245 */
  { "EIKCORE", 133, "CEikAppUi::ProcessCommandParametersL(TApaCommand, TBuf<256> &, const TDesC8 &)" }, /* 246 */
  { "EIKCORE", 134, "CEikAppUi::ProcessMessageL(TUid, const TDesC8 &)" }, /* 247 */
  { "EIKCORE", 142, "CEikDocument::Reserved_1()" }, /* 248 */
  { "EIKCORE", 143, "CEikApplication::Reserved_1()" }, /* 249 */
  { "EIKCORE", 144, "CEikAppUi::Reserved_1()" }, /* 250 */
  { "EIKCORE", 146, "CEikDocument::Reserved_2()" }, /* 251 */
  { "EIKCORE", 147, "CEikAppUi::Reserved_2()" }, /* 252 */
  { "EIKCORE", 149, "CEikAppUi::Reserved_3()" }, /* 253 */
  { "EIKCORE", 150, "CEikAppUi::Reserved_4()" }, /* 254 */
  { "EIKCORE", 151, "CEikApplication::ResourceFileName() const" }, /* 255 */
  { "EIKCORE", 155, "CEikDocument::RestoreL(const CStreamStore &, const CStreamDictionary &)" }, /* 256 */
  { "EIKCORE", 157, "MEikMenuObserver::RestoreMenuL(CCoeControl *, int, MEikMenuObserver::TMenuType)" }, /* 257 */
  { "EIKCORE", 161, "CEikDocument::SaveL()" }, /* 258 */
  { "EIKCORE", 179, "CEikAppUi::SetEmphasis(CCoeControl *, int)" }, /* 259 */
  { "EIKCORE", 198, "CEikAppUi::StopDisplayingMenuBar()" }, /* 260 */
  { "EIKCORE", 200, "CEikDocument::StoreL(CStreamStore &, CStreamDictionary &) const" }, /* 261 */
  { "EIKCORE", 204, "CEikDocument::UpdateTaskNameL(CApaWindowGroupName *)" }, /* 262 */
  { "EIKCORE", 206, "CEikAppUi::ValidFileType(TUid) const" }, /* 263 */
  { "EIKCORE", 213, "CEikDocument::~CEikDocument()" }, /* 264 */
  { "EIKCORE", 214, "CEikApplication::~CEikApplication()" }, /* 265 */
  { "EIKCORE", 219, "CEikDocument::CEikDocument(CEikApplication &)" }, /* 266 */
  { "EIKCORE", 222, "CEikApplication::CEikApplication()" }, /* 267 */
  { "EIKCORE", 224, "CEikAppUi::CEikAppUi()" }, /* 268 */
  { "EIKCORE", 226, "MEikMenuObserver::Reserved_1_MenuObserver()" }, /* 269 */
  { "EIKCORE", 233, "CEikAppUi::ApplicationRect() const" }, /* 270 */
  { "EIKCORE", 253, "CEikDocument::SaveL(MSaveObserver::TSaveType)" }, /* 271 */
  { "EIKCORE", 264, "CEikAppUi::MopSupplyObject(TTypeUid)" }, /* 272 */
  { "EIKCORE", 290, "CEikAppUi::MopNext()" }, /* 273 */
  { "ESOCK", 34, "RHostResolver::Cancel()" }, /* 274 */
  { "ESOCK", 42, "RHostResolver::Close()" }, /* 275 */
  { "ESOCK", 45, "RSocket::Close()" }, /* 276 */
  { "ESOCK", 48, "RSocketServ::Connect(unsigned int)" }, /* 277 */
  { "ESOCK", 49, "RSocket::Connect(TSockAddr &, TRequestStatus &)" }, /* 278 */
  { "ESOCK", 62, "RSocketServ::FindProtocol(const TBuf<32> &, TProtocolDesc &)" }, /* 279 */
  { "ESOCK", 79, "RHostResolver::GetByName(const TDesC16 &, TPckgBuf<TNameRecord> &, TRequestStatus &)" }, /* 280 */
  { "ESOCK", 86, "RHostResolver::GetHostName(TDes16 &, TRequestStatus &)" }, /* 281 */
  { "ESOCK", 87, "RSocket::GetOpt(unsigned int, unsigned int, TDes8 &)" }, /* 282 */
  { "ESOCK", 124, "RHostResolver::Open(RSocketServ &, unsigned int, unsigned int)" }, /* 283 */
  { "ESOCK", 129, "RSocket::Open(RSocketServ &, unsigned int, unsigned int, unsigned int)" }, /* 284 */
  { "ESOCK", 152, "RSocket::RecvOneOrMore(TDes8 &, unsigned int, TRequestStatus &, TPckgBuf<int> &)" }, /* 285 */
  { "ESOCK", 176, "RHostResolver::SetHostName(const TDesC16 &)" }, /* 286 */
  { "ESOCK", 181, "TSockAddr::SetPort(unsigned int)" }, /* 287 */
  { "ESOCK", 201, "RSocket::Write(const TDesC8 &, TRequestStatus &)" }, /* 288 */
  { "ESOCK", 209, "RSocketServ::RSocketServ()" }, /* 289 */
  { "ESOCK", 217, "RSocket::RSocket()" }, /* 290 */
  { "ESOCK", 218, "TSockAddr::TSockAddr()" }, /* 291 */
  { "ESTOR", 21, "RFileReadStream::Attach(RFile &, int)" }, /* 292 */
  { "ESTOR", 22, "RFileWriteStream::Attach(RFile &, int)" }, /* 293 */
  { "ESTOR", 37, "RWriteStream::Close()" }, /* 294 */
  { "ESTOR", 348, "RReadStream::ReadInt16L()" }, /* 295 */
  { "ESTOR", 350, "RReadStream::ReadInt8L()" }, /* 296 */
  { "ESTOR", 355, "RReadStream::ReadL(TDes8 &)" }, /* 297 */
  { "ESTOR", 356, "RReadStream::ReadL(TDes8 &, TChar)" }, /* 298 */
  { "ESTOR", 360, "RReadStream::ReadL(TDes16 &, int)" }, /* 299 */
  { "ESTOR", 367, "RReadStream::ReadUint32L()" }, /* 300 */
  { "ESTOR", 378, "RReadStream::Release()" }, /* 301 */
  { "ESTOR", 392, "RFileWriteStream::Replace(RFs &, const TDesC16 &, unsigned int)" }, /* 302 */
  { "ESTOR", 419, "TMemBuf::Set(unsigned char *, unsigned char *, int)" }, /* 303 */
  { "ESTOR", 442, "RWriteStream::WriteInt16L(int)" }, /* 304 */
  { "ESTOR", 443, "RWriteStream::WriteInt32L(long)" }, /* 305 */
  { "ESTOR", 451, "RWriteStream::WriteL(const TDesC8 &)" }, /* 306 */
  { "ESTOR", 453, "RWriteStream::WriteL(const TDesC16 &)" }, /* 307 */
  { "ESTOR", 454, "RWriteStream::WriteL(const TDesC16 &, int)" }, /* 308 */
  { "ESTOR", 461, "RWriteStream::WriteUint32L(unsigned long)" }, /* 309 */
  { "ESTOR", 490, "RMemReadStream::RMemReadStream(const void *, int)" }, /* 310 */
  { "ESTOR", 515, "TMemBuf::TMemBuf()" }, /* 311 */
  { "ESTOR", 516, "RFileBuf::RFileBuf()" }, /* 312 */
  { "EUSER", 1, "memset" }, /* 313 */
  { "EUSER", 2, "memcpy" }, /* 314 */
  { "EUSER", 3, "CBase::newL(unsigned int)" }, /* 315 */
  { "EUSER", 13, "CActiveScheduler::Add(CActive *)" }, /* 316 */
  { "EUSER", 22, "CTimer::After(TTimeIntervalMicroSeconds32)" }, /* 317 */
  { "EUSER", 31, "User::AllocLC(int)" }, /* 318 */
  { "EUSER", 34, "TDesC16::AllocLC() const" }, /* 319 */
  { "EUSER", 35, "User::AllocL(int)" }, /* 320 */
  { "EUSER", 38, "TDesC16::AllocL() const" }, /* 321 */
  { "EUSER", 45, "User::Alloc(int)" }, /* 322 */
  { "EUSER", 48, "TDesC16::Alloc() const" }, /* 323 */
  { "EUSER", 54, "TDes8::AppendFormat(TRefByValue<const TDesC8>, ...)" }, /* 324 */
  { "EUSER", 68, "TDes16::AppendNumFixedWidth(unsigned int, TRadix, int)" }, /* 325 */
  { "EUSER", 82, "TDes16::AppendNum(int)" }, /* 326 */
  { "EUSER", 83, "RArrayBase::Append(const void *)" }, /* 327 */
  { "EUSER", 84, "RPointerArrayBase::Append(const void *)" }, /* 328 */
  { "EUSER", 85, "TDes8::Append(TChar)" }, /* 329 */
  { "EUSER", 87, "TDes8::Append(const TDesC8 &)" }, /* 330 */
  { "EUSER", 88, "TDes8::Append(const TDesC16 &)" }, /* 331 */
  { "EUSER", 89, "TDes16::Append(TChar)" }, /* 332 */
  { "EUSER", 91, "TDes16::Append(const TDesC16 &)" }, /* 333 */
  { "EUSER", 95, "TLex8::Assign(const TDesC8 &)" }, /* 334 */
  { "EUSER", 97, "TLex16::Assign(const TDesC16 &)" }, /* 335 */
  { "EUSER", 98, "TDesC8::AtC(int) const" }, /* 336 */
  { "EUSER", 99, "TDesC16::AtC(int) const" }, /* 337 */
  { "EUSER", 112, "RArrayBase::At(int) const" }, /* 338 */
  { "EUSER", 116, "CArrayFixBase::At(int) const" }, /* 339 */
  { "EUSER", 119, "RPointerArrayBase::At(int) const" }, /* 340 */
  { "EUSER", 150, "RNotifier::CancelNotifier(TUid)" }, /* 341 */
  { "EUSER", 152, "CActive::Cancel()" }, /* 342 */
  { "EUSER", 172, "RHandleBase::Close()" }, /* 343 */
  { "EUSER", 174, "RPointerArrayBase::Close()" }, /* 344 */
  { "EUSER", 202, "Mem::Compare(const unsigned char *, int, const unsigned char *, int)" }, /* 345 */
  { "EUSER", 205, "TDesC8::Compare(const TDesC8 &) const" }, /* 346 */
  { "EUSER", 207, "TDesC16::Compare(const TDesC16 &) const" }, /* 347 */
  { "EUSER", 211, "User::CompressAllHeaps()" }, /* 348 */
  { "EUSER", 214, "CArrayFixBase::Compress()" }, /* 349 */
  { "EUSER", 217, "RPointerArrayBase::Compress()" }, /* 350 */
  { "EUSER", 223, "RNotifier::Connect()" }, /* 351 */
  { "EUSER", 224, "CTimer::ConstructL()" }, /* 352 */
  { "EUSER", 242, "TBufCBase16::Copy(const TDesC16 &, int)" }, /* 353 */
  { "EUSER", 243, "Mem::Copy(void *, const void *, int)" }, /* 354 */
  { "EUSER", 245, "TDes8::Copy(const unsigned char *, int)" }, /* 355 */
  { "EUSER", 246, "TDes8::Copy(const TDesC8 &)" }, /* 356 */
  { "EUSER", 248, "TDes16::Copy(const unsigned short *)" }, /* 357 */
  { "EUSER", 250, "TDes16::Copy(const TDesC8 &)" }, /* 358 */
  { "EUSER", 251, "TDes16::Copy(const TDesC16 &)" }, /* 359 */
  { "EUSER", 265, "RArrayBase::Count() const" }, /* 360 */
  { "EUSER", 266, "RPointerArrayBase::Count() const" }, /* 361 */
  { "EUSER", 295, "TTime::DateTime() const" }, /* 362 */
  { "EUSER", 305, "CArrayFixBase::Delete(int)" }, /* 363 */
  { "EUSER", 312, "TDes16::Delete(int, int)" }, /* 364 */
  { "EUSER", 317, "HBufC8::Des()" }, /* 365 */
  { "EUSER", 318, "HBufC16::Des()" }, /* 366 */
  { "EUSER", 350, "CTimer::DoCancel()" }, /* 367 */
  { "EUSER", 411, "Mem::FillZ(void *, int)" }, /* 368 */
  { "EUSER", 414, "TDes16::FillZ()" }, /* 369 */
  { "EUSER", 416, "Mem::Fill(void *, int, TChar)" }, /* 370 */
  { "EUSER", 419, "TDes16::Fill(TChar)" }, /* 371 */
  { "EUSER", 439, "RPointerArrayBase::FindIsq(const void *, int (*)(const void *, const void *)) const" }, /* 372 */
  { "EUSER", 451, "TDesC16::Find(const TDesC16 &) const" }, /* 373 */
  { "EUSER", 476, "User::Free(void *)" }, /* 374 */
  { "EUSER", 509, "TLex8::Get()" }, /* 375 */
  { "EUSER", 530, "TRect::Height() const" }, /* 376 */
  { "EUSER", 531, "TTime::HomeTime()" }, /* 377 */
  { "EUSER", 535, "User::InactivityTime()" }, /* 378 */
  { "EUSER", 538, "TLex8::Inc()" }, /* 379 */
  { "EUSER", 551, "RArrayBase::InsertIsqSigned(const void *, int)" }, /* 380 */
  { "EUSER", 556, "RPointerArrayBase::InsertIsq(const void *, int (*)(const void *, const void *), int)" }, /* 381 */
  { "EUSER", 557, "CArrayFixBase::InsertL(int, const void *)" }, /* 382 */
  { "EUSER", 561, "CBufBase::InsertL(int, const void *, int)" }, /* 383 */
  { "EUSER", 609, "TChar::IsSpace() const" }, /* 384 */
  { "EUSER", 625, "User::Language()" }, /* 385 */
  { "EUSER", 627, "User::LeaveIfError(int)" }, /* 386 */
  { "EUSER", 630, "User::Leave(int)" }, /* 387 */
  { "EUSER", 632, "TDesC16::Left(int) const" }, /* 388 */
  { "EUSER", 652, "TDesC16::LocateReverse(TChar) const" }, /* 389 */
  { "EUSER", 654, "TDesC16::Locate(TChar) const" }, /* 390 */
  { "EUSER", 681, "TLex8::MarkedToken() const" }, /* 391 */
  { "EUSER", 690, "TDesC16::Match(const TDesC16 &) const" }, /* 392 */
  { "EUSER", 698, "TDesC16::Mid(int) const" }, /* 393 */
  { "EUSER", 699, "TDesC16::Mid(int, int) const" }, /* 394 */
  { "EUSER", 720, "HBufC8::NewLC(int)" }, /* 395 */
  { "EUSER", 732, "HBufC16::NewL(int)" }, /* 396 */
  { "EUSER", 733, "CBufFlat::NewL(int)" }, /* 397 */
  { "EUSER", 738, "CPeriodic::NewL(int)" }, /* 398 */
  { "EUSER", 750, "HBufC16::New(int)" }, /* 399 */
  { "EUSER", 754, "TLex8::NextToken()" }, /* 400 */
  { "EUSER", 755, "TLex16::NextToken()" }, /* 401 */
  { "EUSER", 782, "TDes8::Num(int)" }, /* 402 */
  { "EUSER", 787, "TDes16::Num(int)" }, /* 403 */
  { "EUSER", 809, "User::Panic(const TDesC16 &, int)" }, /* 404 */
  { "EUSER", 818, "TLex8::Peek() const" }, /* 405 */
  { "EUSER", 824, "CleanupStack::PopAndDestroy()" }, /* 406 */
  { "EUSER", 825, "CleanupStack::PopAndDestroy(int)" }, /* 407 */
  { "EUSER", 828, "CleanupStack::Pop()" }, /* 408 */
  { "EUSER", 851, "TDes8::PtrZ()" }, /* 409 */
  { "EUSER", 852, "TDes16::PtrZ()" }, /* 410 */
  { "EUSER", 855, "TDesC8::Ptr() const" }, /* 411 */
  { "EUSER", 856, "TDesC16::Ptr() const" }, /* 412 */
  { "EUSER", 857, "CleanupStack::PushL(TCleanupItem)" }, /* 413 */
  { "EUSER", 858, "CleanupStack::PushL(CBase *)" }, /* 414 */
  { "EUSER", 859, "CleanupStack::PushL(void *)" }, /* 415 */
  { "EUSER", 869, "Math::Rand(TInt64 &)" }, /* 416 */
  { "EUSER", 874, "HBufC16::ReAllocL(int)" }, /* 417 */
  { "EUSER", 926, "User::RequestComplete(TRequestStatus *&, int)" }, /* 418 */
  { "EUSER", 933, "User::ResetInactivityTime()" }, /* 419 */
  { "EUSER", 935, "RArrayBase::Reset()" }, /* 420 */
  { "EUSER", 939, "CArrayFixBase::Reset()" }, /* 421 */
  { "EUSER", 943, "RPointerArrayBase::Reset()" }, /* 422 */
  { "EUSER", 956, "TDesC16::Right(int) const" }, /* 423 */
  { "EUSER", 962, "CActive::RunError(int)" }, /* 424 */
  { "EUSER", 979, "CActive::SetActive()" }, /* 425 */
  { "EUSER", 999, "TDes16::SetLength(int)" }, /* 426 */
  { "EUSER", 1026, "CBufFlat::SetReserveL(int)" }, /* 427 */
  { "EUSER", 1040, "TPoint::SetXY(int, int)" }, /* 428 */
  { "EUSER", 1070, "TDateTime::Set(int, TMonth, int, int, int, int, int)" }, /* 429 */
  { "EUSER", 1094, "TLex8::SkipSpace()" }, /* 430 */
  { "EUSER", 1101, "Math::Sqrt(double &, const double &)" }, /* 431 */
  { "EUSER", 1103, "RNotifier::StartNotifierAndGetResponse(TRequestStatus &, TUid, const TDesC8 &, TDes8 &)" }, /* 432 */
  { "EUSER", 1111, "CPeriodic::Start(TTimeIntervalMicroSeconds32, TTimeIntervalMicroSeconds32, TCallBack)" }, /* 433 */
  { "EUSER", 1114, "User::StringLength(const unsigned char *)" }, /* 434 */
  { "EUSER", 1137, "User::TickCount()" }, /* 435 */
  { "EUSER", 1148, "TTrap::Trap(int &)" }, /* 436 */
  { "EUSER", 1156, "TDes16::Trim()" }, /* 437 */
  { "EUSER", 1164, "TTrap::UnTrap()" }, /* 438 */
  { "EUSER", 1187, "TLex8::Val(long &)" }, /* 439 */
  { "EUSER", 1203, "TLex16::Val(long &)" }, /* 440 */
  { "EUSER", 1210, "User::WaitForRequest(TRequestStatus &)" }, /* 441 */
  { "EUSER", 1222, "TRect::Width() const" }, /* 442 */
  { "EUSER", 1243, "TTime::YearsFrom(TTime) const" }, /* 443 */
  { "EUSER", 1244, "TDes8::ZeroTerminate()" }, /* 444 */
  { "EUSER", 1245, "TDes16::ZeroTerminate()" }, /* 445 */
  { "EUSER", 1255, "CArrayFixBase::~CArrayFixBase()" }, /* 446 */
  { "EUSER", 1262, "CBase::~CBase()" }, /* 447 */
  { "EUSER", 1264, "CTimer::~CTimer()" }, /* 448 */
  { "EUSER", 1265, "CActive::~CActive()" }, /* 449 */
  { "EUSER", 1278, "RArrayBase::RArrayBase(int)" }, /* 450 */
  { "EUSER", 1281, "TBufBase16::TBufBase16(const unsigned short *, int)" }, /* 451 */
  { "EUSER", 1282, "TBufBase16::TBufBase16(const TDesC16 &, int)" }, /* 452 */
  { "EUSER", 1283, "TBufBase16::TBufBase16(int)" }, /* 453 */
  { "EUSER", 1292, "TBufCBase16::TBufCBase16()" }, /* 454 */
  { "EUSER", 1294, "TBufCBase16::TBufCBase16(const TDesC16 &, int)" }, /* 455 */
  { "EUSER", 1324, "CArrayFixBase::CArrayFixBase(CBufBase *(*)(int), int, int)" }, /* 456 */
  { "EUSER", 1347, "RPointerArrayBase::RPointerArrayBase()" }, /* 457 */
  { "EUSER", 1359, "CBase::CBase()" }, /* 458 */
  { "EUSER", 1366, "TPtr8::TPtr8(unsigned char *, int)" }, /* 459 */
  { "EUSER", 1367, "TPtr8::TPtr8(unsigned char *, int, int)" }, /* 460 */
  { "EUSER", 1369, "TRect::TRect()" }, /* 461 */
  { "EUSER", 1370, "TRect::TRect(const TSize &)" }, /* 462 */
  { "EUSER", 1373, "TRect::TRect(int, int, int, int)" }, /* 463 */
  { "EUSER", 1376, "TTime::TTime(const TDateTime &)" }, /* 464 */
  { "EUSER", 1377, "CTimer::CTimer(int)" }, /* 465 */
  { "EUSER", 1379, "TInt64::TInt64(int)" }, /* 466 */
  { "EUSER", 1381, "TPtr16::TPtr16(unsigned short *, int)" }, /* 467 */
  { "EUSER", 1385, "TPtrC8::TPtrC8(const unsigned char *)" }, /* 468 */
  { "EUSER", 1386, "TPtrC8::TPtrC8(const unsigned char *, int)" }, /* 469 */
  { "EUSER", 1387, "TPtrC8::TPtrC8(const TDesC8 &)" }, /* 470 */
  { "EUSER", 1395, "CActive::CActive(int)" }, /* 471 */
  { "EUSER", 1407, "TPtrC16::TPtrC16(const unsigned short *)" }, /* 472 */
  { "EUSER", 1408, "TPtrC16::TPtrC16(const unsigned short *, int)" }, /* 473 */
  { "EUSER", 1409, "TPtrC16::TPtrC16(const TDesC16 &)" }, /* 474 */
  { "EUSER", 1422, "TVersion::TVersion()" }, /* 475 */
  { "EUSER", 1426, "RNotifier::RNotifier()" }, /* 476 */
  { "EUSER", 1430, "TBufBase8::TBufBase8(const TDesC8 &, int)" }, /* 477 */
  { "EUSER", 1431, "TBufBase8::TBufBase8(int)" }, /* 478 */
  { "EUSER", 1432, "TBufBase8::TBufBase8(int, int)" }, /* 479 */
  { "EUSER", 1455, "__addsf3" }, /* 480 */
  { "EUSER", 1502, "HBufC16::operator=(const unsigned short *)" }, /* 481 */
  { "EUSER", 1503, "HBufC16::operator=(const TDesC16 &)" }, /* 482 */
  { "EUSER", 1504, "__builtin_delete" }, /* 483 */
  { "EUSER", 1505, "__builtin_new" }, /* 484 */
  { "EUSER", 1506, "__builtin_vec_delete" }, /* 485 */
  { "EUSER", 1507, "__builtin_vec_new" }, /* 486 */
  { "EUSER", 1513, "__divsf3" }, /* 487 */
  { "EUSER", 1514, "__divsi3" }, /* 488 */
  { "EUSER", 1517, "TUid::operator==(const TUid &) const" }, /* 489 */
  { "EUSER", 1524, "__eqsf2" }, /* 490 */
  { "EUSER", 1525, "__extendsfdf2" }, /* 491 */
  { "EUSER", 1527, "__fixsfsi" }, /* 492 */
  { "EUSER", 1529, "__floatsisf" }, /* 493 */
  { "EUSER", 1535, "__gtsf2" }, /* 494 */
  { "EUSER", 1538, "__lesf2" }, /* 495 */
  { "EUSER", 1540, "TInt64::operator<(const TInt64 &) const" }, /* 496 */
  { "EUSER", 1542, "__ltsf2" }, /* 497 */
  { "EUSER", 1569, "__modsi3" }, /* 498 */
  { "EUSER", 1571, "__mulsf3" }, /* 499 */
  { "EUSER", 1582, "CBase::operatornew(unsigned int)" }, /* 500 */
  { "EUSER", 1611, "__pure_virtual" }, /* 501 */
  { "EUSER", 1614, "__subsf3" }, /* 502 */
  { "EUSER", 1615, "__truncdfsf2" }, /* 503 */
  { "EUSER", 1616, "__udivsi3" }, /* 504 */
  { "EUSER", 1617, "__umodsi3" }, /* 505 */
  { "EZLIB", 4, "CEZCompressor::CompressL(TDes8 &, const TDesC8 &, int)" }, /* 506 */
  { "EZLIB", 5, "CEZDecompressor::DecompressL(TDes8 &, const TDesC8 &)" }, /* 507 */
  { "FBSCLI", 16, "CFbsBitmap::Create(const TSize &, TDisplayMode)" }, /* 508 */
  { "FBSCLI", 17, "CFbsBitmap::DataAddress() const" }, /* 509 */
  { "FBSCLI", 21, "CFbsBitmap::DisplayMode() const" }, /* 510 */
  { "FBSCLI", 76, "CFbsBitmap::Load(const TDesC16 &, long, int)" }, /* 511 */
  { "FBSCLI", 110, "CFbsBitmap::SizeInPixels() const" }, /* 512 */
  { "FBSCLI", 135, "CFbsBitmap::CFbsBitmap()" }, /* 513 */
  { "GAMECOMMS", 2, "gc2_BluetoothPowerState" }, /* 514 */
  { "GAMECOMMS", 3, "gcx_Disc_Cancel" }, /* 515 */
  { "GAMECOMMS", 6, "gc2_ConnectState" }, /* 516 */
  { "GAMECOMMS", 7, "gc2_Connect" }, /* 517 */
  { "GAMECOMMS", 8, "gc2_ConnectClient" }, /* 518 */
  { "GAMECOMMS", 9, "gc2_ConnectionRole" }, /* 519 */
  { "GAMECOMMS", 11, "gc2_DeclareRemoteDevice" }, /* 520 */
  { "GAMECOMMS", 14, "gc2_Disconnect" }, /* 521 */
  { "GAMECOMMS", 15, "gc2_DisconnectClient" }, /* 522 */
  { "GAMECOMMS", 20, "gc2_GetLocalDeviceName" }, /* 523 */
  { "GAMECOMMS", 27, "gc2_NewL" }, /* 524 */
  { "GAMECOMMS", 28, "gcx_Disc_NewL" }, /* 525 */
  { "GAMECOMMS", 32, "gc2_SendData" }, /* 526 */
  { "GAMECOMMS", 33, "gc2_SendDataTo" }, /* 527 */
  { "GAMECOMMS", 34, "gc2_SetBluetoothPowerState" }, /* 528 */
  { "GAMECOMMS", 36, "gc2_SetHostAcceptMode" }, /* 529 */
  { "GAMECOMMS", 39, "gc2_StartClientL" }, /* 530 */
  { "GAMECOMMS", 40, "gc2_StartHostL" }, /* 531 */
  { "GAMECOMMS", 56, "gc2_SetLocalDeviceName" }, /* 532 */
  { "GAMECOMMS", 57, "gcx_Disc_StartL_57=gcx_Disc_StartL" }, /* 533 */
  { "GAMEUTILS", 16, "UNKNOWN::GAMEUTILS@16" }, /* 534 */
  { "GDI", 181, "CFont::MeasureText(const TDesC16 &, const CFont::TMeasureTextInput *, CFont::TMeasureTextOutput *) const" }, /* 535 */
  { "HAL", 1, "HAL::Get(HALData::TAttribute, int &)" }, /* 536 */
  { "INSOCK", 9, "TInetAddr::Output(TDes16 &) const" }, /* 537 */
  { "INSOCK", 10, "TInetAddr::SetAddress(unsigned long)" }, /* 538 */
  { "INSOCK", 13, "TInetAddr::TInetAddr()" }, /* 539 */
  { "INSOCK", 16, "TInetAddr::Address() const" }, /* 540 */
  { "INSTENG", 5, "CInstallationFile::NewL()" }, /* 541 */
  { "INSTENG", 7, "CInstallationFile::OpenL(RFs &, const TDesC16 &, TFileMode)" }, /* 542 */
  { "INSTENG", 8, "CInstallationFile::Close()" }, /* 543 */
  { "INSTENG", 12, "CInstallationFile::Type() const" }, /* 544 */
  { "INSTENG", 13, "CInstallationFile::Uid(int) const" }, /* 545 */
  { "INSTENG", 14, "CInstallationFile::Flags() const" }, /* 546 */
  { "INSTENG", 16, "CInstallationFile::AppVersionMajor() const" }, /* 547 */
  { "INSTENG", 17, "CInstallationFile::AppVersionMinor() const" }, /* 548 */
  { "INSTENG", 18, "CInstallationFile::AppVersionBuild() const" }, /* 549 */
  { "INSTENG", 20, "CInstallationFile::NumberOfPkgLines() const" }, /* 550 */
  { "INSTENG", 22, "CInstallationFile::NumberOfDependencies() const" }, /* 551 */
  { "INSTENG", 24, "CInstallationFile::InstallationDrive(TChar &) const" }, /* 552 */
  { "INSTENG", 26, "CInstallationFile::GetLanguagesL(CArrayFix<TLanguage> &) const" }, /* 553 */
  { "INSTENG", 29, "CInstallationFile::AllocReadForApplicationNameLC() const" }, /* 554 */
  { "INSTENG", 39, "CInstallationFileInfoReader::NewLC(CInstallationFile &, int)" }, /* 555 */
  { "INSTENG", 41, "CInstallationFileInfoReader::IsLanguageDependent() const" }, /* 556 */
  { "INSTENG", 42, "CInstallationFileInfoReader::FileType() const" }, /* 557 */
  { "INSTENG", 43, "CInstallationFileInfoReader::FileOption(TInstFileOption &) const" }, /* 558 */
  { "INSTENG", 44, "CInstallationFileInfoReader::AllocReadForSourceLC() const" }, /* 559 */
  { "INSTENG", 45, "CInstallationFileInfoReader::AllocReadForDestinationLC() const" }, /* 560 */
  { "INSTENG", 60, "CInstallationDependencyInfoReader::NewLC(CInstallationFile &, int)" }, /* 561 */
  { "INSTENG", 62, "CInstallationDependencyInfoReader::Uid() const" }, /* 562 */
  { "INSTENG", 63, "CInstallationDependencyInfoReader::MajorVersion() const" }, /* 563 */
  { "INSTENG", 64, "CInstallationDependencyInfoReader::MinorVersion() const" }, /* 564 */
  { "INSTENG", 65, "CInstallationDependencyInfoReader::BuildVersion() const" }, /* 565 */
  { "INSTENG", 66, "CInstallationDependencyInfoReader::AllocReadForDependencyNameLC() const" }, /* 566 */
  { "IROBEX", 4, "CObexClient::Connect(TRequestStatus &)" }, /* 567 */
  { "IROBEX", 7, "CObexClient::Disconnect(TRequestStatus &)" }, /* 568 */
  { "IROBEX", 11, "CObexBaseObject::Name()" }, /* 569 */
  { "IROBEX", 12, "CObexClient::NewL(TObexProtocolInfo &)" }, /* 570 */
  { "IROBEX", 14, "CObexBufObject::NewL(CBufBase *)" }, /* 571 */
  { "IROBEX", 16, "CObexClient::Put(CObexBaseObject &, TRequestStatus &)" }, /* 572 */
  { "IROBEX", 24, "CObexBaseObject::SetNameL(const TDesC16 &)" }, /* 573 */
  { "IROBEX", 39, "CObexClient::Abort()" }, /* 574 */
  { "MEDIACLIENTAUDIOSTREAM", 1, "CMdaAudioOutputStream::NewL(MMdaAudioOutputStreamCallback &, CMdaServer *)" }, /* 575 */
  { "MSGS", 143, "CMsvSession::OpenAsyncL(MMsvSessionObserver &)" }, /* 576 */
  { "PLPVARIANT", 6, "PlpVariant::GetMachineIdL(TBuf<128> &)" }, /* 577 */
  { "SDPAGENT", 4, "CSdpAgent::AttributeRequestL(unsigned long, unsigned short)" }, /* 578 */
  { "SDPAGENT", 6, "CSdpAgent::NewL(MSdpAgentNotifier &, const TBTDevAddr &)" }, /* 579 */
  { "SDPAGENT", 7, "CSdpAgent::NextRecordRequestL()" }, /* 580 */
  { "SDPAGENT", 9, "CSdpAgent::SetRecordFilterL(const CSdpSearchPattern &)" }, /* 581 */
  { "SDPDATABASE", 3, "CSdpSearchPattern::AddL(const TUUID &)" }, /* 582 */
  { "SDPDATABASE", 58, "CSdpSearchPattern::NewL()" }, /* 583 */
  { "SYSAGT", 2, "RSystemAgent::GetState(TUid)" }, /* 584 */
  { "SYSAGT", 4, "RSystemAgent::NotifyEventCancel()" }, /* 585 */
  { "SYSAGT", 8, "RSystemAgent::NotifyOnEvent(TSysAgentEvent &)" }, /* 586 */
  { "SYSAGT", 12, "TSysAgentEvent::SetRequestStatus(TRequestStatus &)" }, /* 587 */
  { "SYSAGT", 13, "TSysAgentEvent::SetUid(TUid)" }, /* 588 */
  { "SYSAGT", 14, "TSysAgentEvent::State()" }, /* 589 */
  { "SYSAGT", 18, "RSystemAgent::RSystemAgent()" }, /* 590 */
  { "SYSAGT", 20, "RSystemAgentBase::Connect()" }, /* 591 */
  { "SYSAGT", 21, "TSysAgentEvent::TSysAgentEvent()" }, /* 592 */
  { "WS32", 58, "CWsBitmap::Create(const TSize &, TDisplayMode)" }, /* 593 */
  { "WS32", 245, "RWindowBase::Size() const" }, /* 594 */
  { "WS32", 289, "CWsBitmap::CWsBitmap(RWsSession &)" }, /* 595 */
  { "WS32", 348, "CDirectScreenAccess::NewL(RWsSession &, CWsScreenDevice &, RWindowBase &, MDirectScreenAccess &)" }, /* 596 */
  { "WS32", 350, "CDirectScreenAccess::StartL()" }, /* 597 */
};

#endif
