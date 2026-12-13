# GPGS and the Tektronix step-list library: research report (2026-12-05)

Read-only research. Nothing in any repository was changed.

Sources: `GPGS p.X (pdf N)` = GPGS-F User's Guide 8th ed. 1995,
NDInsight repository, Developer/Graphics/GPGS-F-Users-Guide-8th-edition-1995.pdf (X = printed
page, N = PDF page; copyright SINTEF DELAB / NORSIGD, p.ii; summarised, only call
names and argument lists copied). `LIB-MD:n` = NDInsight repository, Developer/Graphics/GKS-AND-GPGS-GRAPHICS-LIBRARIES.md.
`SPEC:n` / `ANA:n` / `GLIB:n` / `PLAN:n` / `WCD:n` = sintranx repository, src/docs/
spec-tektronix-library-needs.md / analysis-graphics-tektronix-gks.md / graphics-library.md /
plan-tektronix.md / window-call-design.md. sintranx repository, src/docs/os-design.md was read
and has NO graphics part (no draw/graphics/GKS/Tektronix/175). Not read: sintranx
src/docs/research/gks-*.md. "Inferred" = reasoned, not read in a source; "not checked" = unverified.

## 1. GPGS in short

### 1.1 Model
- Library in the program: FORTRAN subroutines; device code in linked driver modules; new device = new driver + table update (GPGS p.1-1, pdf 17). Each driver has a 4-letter link name (p.E-1, E-3).
- `GPGS` first call; `GPGSOF` closes (p.1-1, p.24-5).
- Devices: `NITDEV(Idev)` opens a driver by number; up to 4 open, output to 1 active; last opened is active; `SELDEV` switches; `RLSDEV` closes and deletes its retained segments; `CLRDEV(Idev,Iopt)` clears screen / new paper; NITDEV clears too (p.1-2, 1-3, pdf 18-19).
- Destination: NITDEV says which kind of device, not where. Default = the terminal running the program. `DEVOPT` integer option 1 = output channel/file (p.1-2, 1-4). On ND: number tried as FORTRAN file, else SINTRAN logical device number; linking is site-specific (p.D-1, pdf 223).
- Graphic mode: GPGS switches the terminal into graphic mode at segment open, back at close; `UPDAT(0)` forces out + flushes (p.1-5, pdf 21).
- Coordinates: user (REAL) -> system 4x4 matrix -> window coords -> clip (if on) -> driver maps by viewport to NDC -> device dots (p.2-1..2-5, pdf 23-27). NDC 0..1 = largest square, lower-left origin, longer side past 1.0, Z toward viewer (p.2-2).
- `WINDW(W2arr)`/`WINDW3(W3arr)`, `VPORT(V2arr)`/`VPORT3(V3arr)`, order [Xlow,Xhigh,Ylow,Yhigh(,Zlow,Zhigh)]; viewport only while no segment open; default 0..1; only last setting kept (p.2-2, 2-3). `CLICTL(Iswtch)` clipping, off by default (p.2-4).
- Segments: all drawing inside `BGNPIC(Ident)`..`ENDPIC`; Ident 1..4095 on 16-bit integers; device calls not allowed while open; finished segment cannot change (p.3-1 pdf 29, p.14-1).
- Pseudo segments: device-independent, kept in user array (`NITBUF`) or disc library (`NITLIB`,`GUFSOP`), re-inserted with `INSERT`/`INSLIB` under the current matrix. Retained segments: per terminal, in the terminal or in GPGS buffers via the "SIMU" module; visibility, translate, delete, priority, pick (p.14-1, 14-2 pdf 131-132; p.E-4 pdf 228).
- `RETAIN(Iswtch)` off by default; on a device without selective erase, hiding/deleting = clear + redraw all visible retained segments; `DEFER`, `UPDAT`, `REDRAW` control timing; non-retained drawing vanishes on such redraw (p.16-1..16-3, pdf 147-149).
- Current position (logical pen); undefined at segment open. Linetype 0 = move; there is NO separate move call, `LINE(X,Y,0)` moves (p.4-1, pdf 31).
- Linetypes `Ivis` 0 invisible, 1 solid, 2 endpoint, 3 dotted, 4 dashed, 5 dash-dot = same on all devices; 6+ driver-chosen; unsupported -> solid; range 0..255 (p.4-1, p.F-1). Own patterns ch.9.
- `MARKER(Imar)` centred on current position, which stays; `MSIZE` in NDC; markers ignore modelling transforms; hardware if possible else 9 software shapes 0..8 (p.4-12, pdf 42).
- Text at current position (default lower-left), position moves to lower-right after. `CHARC` main; `CHARS`,`CHARA` older; `CHARI/F/E` numbers; `*.` ends a string. SOFTWARE (vector) TEXT IS DEFAULT: `SOFCHA(1)` default, 0 = hardware (p.7-1 pdf 65, p.7-6 pdf 70).
- Colour: index into table, 0 = background; `COTIND`; tables Fixed / Static / Dynamic; `COTRGB/COTHLS/COTHSV`; first 8 entries have common defaults; max 32768 (p.11-1, 11-2, pdf 107-108).
- Polygons `POLY` etc., convex/concave/holes; solid/hatch/pattern; SOFTWARE HATCH ON EVERY DEVICE; pixel arrays `PIXARR`, read back `DATPIX` (p.12-2, 12-3 pdf 114-115; p.E-2 pdf 226).
- Modelling transforms change one 4x4 matrix; `IDEN`, `BGNTRN`/`ENDTRN` stack, `TRAN/COMP/SAVTRN`; `PERS`, `AXON` projections; existing drawing unaffected (p.6-1 pdf 47, ch.6).
- Image transforms: only translation, `VXLAT`/`VXLAT3`/`VIDEN`, retained segments, NDC, not cumulative (p.18-1, pdf 155).
- 3D: every drawing call has a 3D form; 2D drawn at last Z; hidden line/surface module ch.22 (p.4-1).
- Input tools: 2 text, 3 pick, 101-199 valuators, 201-299 locators (201 cursor, 202 tablet), 400-499 buttons, 900-999 escapes; request/sample/event modes; locators return NDC (p.8-1..8-3, pdf 79-81).
- Multi-window devices (X11 first): `NITDWI` etc.; window 1 from NITDEV; one colour table for all (p.21-1, 21-2, pdf 169-170).
- C binding: `c_` + name, by value, pointers for outputs, on top of FORTRAN (p.H-1, H-2, pdf 311-312).
- `INQGPV(Ibasv,Isubv)` yymm versions (p.1-6).

### 1.2 Drivers that matter (appendix E; the manual gives NO driver bytes, also LIB-MD:217)
- 20 'TX14' Tektronix 4010-4013 + compatibles: NDC 1.3x1.0, res 1/780, no options; tools 2,3,4,201,202; retained segs in GPGS SIMU; NO selective erase; VXLAT only; 1 colour; 5 SOFTWARE linetypes; hardware text 1 size 1 direction; markers by driver software (pdf 246).
- 21 'TX14' 4014-4015: res 1/3120; 5 HARDWARE linetypes; hardware text 4 sizes; else as 20 (pdf 247).
- 63 'TDGO' TDV 2200 graphic option: res 1/522 x 1/336; selective erase; 1 colour; solid polygon fill; 10 patterns + 9 user 8x8; pixel array draw + readback; 5 hw linetypes; hw text 9 sizes 4 directions; hw circle arcs; software markers (pdf 262).
- 72 'XWDW' X11: up to 30 windows, fill, pixel arrays, arcs, 10 linetypes, width 1-6 (pdf 271-272). 73 'TECH' ND Technostation via "Leonardo", 255 dynamic colours (pdf 273). 75 'NOWS' ND OWS-55/85, 7 fixed colours, rectangle fill (pdf 275). 0 'PSEU' pseudo device (pdf 227).
- Mismatch: driver 63 says 522 x 336; ANA:66 says TD720 is 720 x 336. Not checked which (or whether they measure different things).

### 1.3 Call list with arguments (appendix F, pdf 292-305; routine number from appendix G, pdf 307-308, in brackets)
Naming (p.F-1): I.. integer else REAL; ..arr array; Ident segment; Idev driver; Ivis linetype; Tmat 4x4. Output arguments are underlined in the manual; the underline is lost in text extraction, so outputs are NOT marked here (appendix H shows them as pointers).

- System/devices: GPGS (17), GPGSOF, NITDEV(Idev) (1), RLSDEV(Idev) (2), SELDEV(Idev) (3), CLRDEV(Idev,Iopt) (4), INQDRV(Idev,Istat) (5), DEVOPT(Iarr,Ilthi,Rarr,Ilthr,Carr,Ilthc) (19), NITOPT(Iarr,Ilth) (14), UPDAT(Iregen) (15), INQGPV(Ibasv,Isubv) (53); Unix only: Iunit=NITTTY(Idev,Filename), CLSTTY(Iunit).
- Viewing: WINDW(W2arr) (20), WINDW3(W3arr) (21), VPORT(V2arr) (40), VPORT3(V3arr) (41), CLICTL(Iswtch) (22).
- Segments/storage: BGNPIC(Ident) (60), ENDPIC (61), DELPIC(Ident) (64), RETAIN(Iswtch) (166), DEFER(Idefer,Ialdev) (16), REDRAW (18), BGNBTC (167), ENDBTC (168), VISPIC(Ident,Isw) (65), BLIPIC(Ident,Isw) (63), PRIPIC(Ident,Ipri) (62), LPSPIC(Ident,Isw) (66), NITBUF(Iarr,Length) (6), RLSBUF(Iarr) (7), SELBUF(Iarr) (8), NITLIB(Iunit) (10), RLSLIB(Iunit) (11), SELLIB(Iunit) (12), CLRLIB(Iunit) (13), GUFSOP(Iunit,Fname,Nrec,Fstat,Istat), GUFSCL(Iunit,Istat), SAVPIC(Idold,Idnew) (67), RESPIC(Idold,Idnew) (68), INSERT(Ident) (161), INSLIB(Iunit,Ident) (162), REFER(Ident) (160), INSCOL(Imod) (163).
- Background device: BACDEV(Idev) (170), BACVPT(Bvarr) (171), BACDRW (172).
- Lines: LINE(X,Y,Ivis) (106), LINE3(X,Y,Z,Ivis) (104), LINER(Dx,Dy,Ivis) (107), LINER3(Dx,Dy,Dz,Ivis) (105), LINI(Ix,Iy,Ivis) (102), LINI3(Ix,Iy,Iz,Ivis) (100), LINIR(Idx,Idy,Ivis) (103), LINIR3(Idx,Idy,Idz,Ivis) (101).
- Polylines: TABL(Xarr,Yarr,Lthi,Ivis) (126), TABL3(Xarr,Yarr,Zarr,Lthi,Ivis) (124), TABLR(Dxarr,Dyarr,Lthi,Ivis) (127), TABLR3(..3 arrays..,Lthi,Ivis) (125), TABI(Ixarr,Iyarr,Lthi,Ivis) (122), TABI3 (120), TABIR(Idxarr,Idyarr,Lthi,Ivis) (123), TABIR3 (121), AUTOX(Mx,My) (93), AUTOX3(Mx,My,Mz) (94).
- Curves/arcs: CURV(Fx,Fy,Plowl,Uppl,Step,Ivis) (130), CURV3(Fx,Fy,Fz,Plowl,Uppl,Step,Ivis) (128), CURVR(Dfx,Dfy,..) (131), CURVR3 (129), CIRC(Xc,Yc,Angle,Ivis) (110), CIRCR(Dxc,Dyc,Angle,Ivis) (111), CIRC3(Xc,Yc,Zc,Xp,Yp,Zp,Angle,Ivis) (108), CIRCR3(Dxc,Dyc,Dzc,Dxp,Dyp,Dzp,Angle,Ivis) (109), CIRD/CIRDR/CIRD3/CIRDR3 same with Dangle in degrees (114,115,112,113), CIRAPR(Dist) (97), SOFCIR(Isw) (96), ELIP(Xcn,Ycn,Xrad,Yrad,Ang0,Angle,Rotang,Ivis) (280).
- Markers: MARKER(Imar) (146), MSIZE(Size) (198).
- Text: CHARC(Chstri) (145), CHARS(Iarr) (140), CHARA(Iarr,Ilth) (141), CHARI(Intno,Length) (142), CHARF(Flpno,Length,Lfrac) (144), CHARE(Flpno,Length,Lfrac) (143), CSIZES(Xspace,Yspace) (190), CSIZEL(Xlett,Ylett) (191), CSHEA(Shear) (192), CROTA(Angle) (193), CROTAD(Dangle) (194), CJUST(Horiz,Vert) (195), CFONT(Ifont) (196), CLANG(Ilang) (197), CFPROP(Isw) (199), CESCAP(Ichar) (91), SOFCHA(Isw) (90), DATCXC(Chstri,Strlen,Nlines) (316), DATCXA(Iarr,Ilth,Strlen,Nlines) (314), DATCXS(Iarr,Strlen,Nlines) (315), DATCBX(Tx,Ty,Strlen,Nlines,Cx,Cy,Bxarr,Byarr) (317).
- Line look: LPSCAL(Scale) (189), LPPATT(Ivis,Itypar,Rlenar,Length) (270), LPGPGS(Ivis) (271), LPPARA(Ivis,Width,Delta) (272), LPOFFS(Ivis,Offset) (273), LPHOTD(Ivis,Width,Delta) (274), LPSET(Cid,Value) (275), LINWID(Wscal) (188), DEPCTL(Iswtch) (182), BLICTL(Iswtch) (181).
- Colour: COTIND(Ind) (200), COTRGB(Ind1,Red,Green,Blue,Lth) (201), COTHLS(Ind1,Hue,Rlight,Sat,Lth) (202), COTHSV(Ind1,Hue,Sat,Val,Lth) (203), COLOUR(Icol) (184, old).
- Polygons/pixels: POLY(Xarr,Yarr,Lth,Itype) (134), POLYR(Dxarr,Dyarr,Lth,Itype) (135), POLY3(Xarr,Yarr,Zarr,Lth,Itype) (132), POLYR3 (133), PITYP(Iptyp) (211), PISIZ(Dx,Dy,Hdist) (212), PIREF(Xref,Yref) (213), PATDEF(Index,Icarr,Nx,Ny) (209), HTCDEF(Index,Angle) (210), PRCIND(Ind) (216), SOFPOL(Iqual) (208), SOFPIX(Isw) (214), PIXARR(Width,Height,Idimx,Indarr,Nx,Ny) (215), DATPIX(Xwlow,Ywlow,Idimx,Indarr,Nx,Ny,Istat) (321).
- Modelling: IDEN (26), XLAT(Xdisp,Ydisp) (27), XLAT3(Xdisp,Ydisp,Zdisp) (28), ROTA(Angle,Iaxis) (29), ROTAD(Dangle,Iaxis) (33), SCAL(Scale,Iaxis) (30), SHEA(Shear,Iaxis1,Iaxis2) (31), VANS(Xvan,Yvan,Zvan) (32), TRAN(Tmat) (24), COMP(Tmat) (25), SAVTRN(Tmat) (34), BGNTRN (35), ENDTRN (36), PERS(Xeye,Yeye,Zeye) (37), AXON(Xeye,Yeye,Zeye) (38), MODTRN(Imod) (23), SAVMOD(Iswtch) (39).
- Image transforms: VXLAT(Ident,Xdisp,Ydisp) (42), VXLAT3(Ident,Xdisp,Ydisp,Zdisp) (43), VIDEN(Ident) (47).
- Input: REQLOC(Itool,Xndc,Yndc) (223), REQHIT(Itool,Maxnam,Namarr,Lennam) (221), REQVAL(Itool,Value) (222), REQBUT(Itool,Ibutno,Istat) (224), REQTXC(Itool,Chstri,Length) (220); SMPLOC/SMPHIT/SMPVAL/SMPBUT/SMPTXC same args (225-229); ENABLE(Itool) (236), DSABLE(Itool) (237), AWAIT(Time,Itool) (238), FLUSHE(Itool) (239), GETLOC(Xndc,Yndc) (233), GETHIT(Maxnam,Namarr,Lennam) (231), GETVAL(Value) (232), GETBUT(Istat) (234), GETTXC(Chstri,Length) (230), HITPOS(Xndc,Yndc) (235), Index=INWAIT(Time,Ied,Iarr,Lthi,Farr,Lthf) (80), REATOL(Itool,Iarr,Lthi,Farr,Lthf) (81), WRITOL(Iarr,Lthi,Farr,Lthf) (82), INPDEV(Idev) (240), ECHCTL(Itool,Istat) (241), ECHTOL(Itool,Iarr,Lthi,Farr,Lthf) (242), ECHTXC(Itool,Chstri) (243), ECHVP(Itool,Varr) (244).
- Pick names: NAME(Iname) (185), BGNNAM(Iname) (186), ENDNAM (187), LPSCTL(Isw) (180).
- Conversion: NDCWIN(Xndc,Yndc,Zndc,Xwin,Ywin,Zwin) (247), WINNDC(...) (248; manual prints "Xwin,Ywin,Zwin,Zndc,Yndc,Zndc", probably a misprint, not checked), WINUSR(Invert,Xwin,Ywin,Zwin,Xusr,Yusr,Zusr) (249), USRWIN(Xusr,Yusr,Zusr,Xwin,Ywin,Zwin) (250).
- Device windows: NITDWI(Idwi,Ityp,Iref) (400), RLSDWI (401), CLRDWI (402), SELDWI (403), VISDWI(Idwi,Isw) (404), RDRDWI (405), POPDWI(Idwi,Isw) (406), MOVDWI(Idwi,Ixpos,Iypos,Imod,Icorn) (407), RSZDWI(Idwi,Iwid,Ihei,Imod) (408), RPADWI(Idwi,Iref,Ireftp) (409), INQDWI(Idwi,Iwsid,Ichg) (410), DATDWI(Idwi,Iarr,Lthi,Farr,Lthf) (411), INPDWI(Idwi,Isw) (412), READWI(Idwi).
- Hidden lines: NITHID (260), HIDCTL(Isw) (261), INSHID(Iopts,Length) (262), BFACEV(Isw) (263).
- Queries: DATDEV(Iarr,Lthi,Farr,Lthf) (300), DATDNO(Idev) (301), DATPNO(Ident) (302), DATBUF(Iarr,Lthi) (303), DATLIB(Iarr,Lthi) (304), DATVP(Varr3) (305), DATWIN(Warr3) (306), DATATR(Iarr,Lthi,Farr,Lthf) (310), DATCIR(Imod,Dist) (311), DATCLI(Iswtch) (312), DATCHR(Iarr,Lthi,Farr,Lthf) (313), DATMAR(Size) (318), DATPOS(Xpos,Ypos,Zpos) (319), DATUSR(Xusr,Yusr,Zusr) (320), DATHID(Iarr,Lthi) (322), DATPAR(Ipolsz,Icros,Ipatsz) (323), DATFNU(Ifontu,Ierru) (324), SETFNU(Ifontu,Ierru) (52).
- Errors: MSGLEV(Ilevel) (50), ERFILE(Ifile) (51), ERROUT(Iarr), LOGERR(Iarr).
- Add-ons GRAPHISTO (600-699) and SURRENDER (700-799): p.G-3, G-4, not listed.
- Which of these exist in NOTIS-BG's "GPGS VERSION 8200" (1982, LIB-MD:162) is not known; the device-window group came with X11 (p.21-1) and is surely not in it (inferred).

## 2. How an old ND program reaches GPGS; routes (a) and (b)

Evidence:
- GPGS + chosen drivers are linked INTO the program (p.1-1, p.E-1); output to the program's terminal or a chosen LDN/file (p.1-2, p.D-1).
- NOTIS-BG: GPGS entry points in link library BG-PART5-B03; GPGS error texts only in (NOTIS)BG-PR0-EN-C04:PROG; install guide lists GPGS driver numbers "NOTIS terminal 20", 4105 = 62 (LIB-MD:241-244, ANA:87-92, ANA:110-111).
- That NOTIS-BG sends plain 4010 codes is a GUESS, no capture (LIB-MD:246, ANA:103-104). Whether BG-UI*/BG-RAST draw through GPGS: not checked (LIB-MD:248).
- NOTIS-BG asks the TD720 identify `ESC " 17 h` and refuses to draw without it (ANA:56-60, SPEC:73-77). That is a TD720 command, so the "NOTIS terminal" is a TDV 2200 with graphic option and the program MAY use GPGS driver 63 as well as or instead of 20. Which drivers are linked into BG-PR0: not checked (inferred only).

Route (a), the program's own GPGS, bytes decoded by the new library:
- Only route for existing binaries; NOTIS-BG exists only as :PROG files, no objects, no GPGS on any image (ANA:86-92, LIB-MD:250).
- Matches the decided path: decoder in RetroTermWeb C (SPEC:5-6, ANA:121-125), run headless per terminal in sintranx (SPEC:64-66).
- Storage-tube rule (SPEC:36-37) fits driver 20/21: no selective erase, so GPGS itself clears and redraws on change.
- What the step list will receive from driver 20 (inferred from driver page + SOFCHA default, not measured): text mostly as VECTORS (software text default, p.7-6; hardware text only after SOFCHA(0), 1 size); dashed lines as many short solid vectors (software linetypes; driver 21 uses hardware styles); markers as small vector shapes; filled polygons as hatch lines (p.E-2); circles as short vectors. So many tiny vectors: a polyline step is worth having.
- If driver 63 is used: terminal is expected to do fill, circles, patterns, pixel arrays + readback, selective erase (pdf 262) - TD720 commands beyond 4010; step list would need fill/circle/erase steps. PLAN:18-19 already lists ND extras (filled rectangles, circles, 7-byte crosshair reply). Which bytes driver 63 sends: not known.
- Against: speed bounded by GPGS running in the emulated CPU, not decoding (ANA:131-140, reasoned not measured); segments, colours, pick names and sharp text are lost in the byte stream.

Route (b), native GPGS in sintranx. How calls could reach sintranx (inferred, none checked):
- b1 replacement GPGS library (PLANC/FORTRAN, ND-100 + ND-500) with the same entry names, filling 175B batches. Needs RE-LINKING; no objects for NOTIS-BG, so it does not help NOTIS-BG.
- b2 a new GPGS driver number emitting 175B batches. Needs GPGS-F source/objects (NORSIGD property, LIB-MD:166-167; none on images, LIB-MD:250) and re-linking.
- b3 trapping GPGS entry addresses in a loaded :PROG inside the emulator. Fragile, per binary. Not recommended.
- b4 a native C GPGS-shaped API for new native programs and ndtermx (section 3).
Against the sintranx docs:
- Docs plan only GKS natively: 175B blocks 1400-1777 reserved for GKS (WCD:96-99); "Later the thin GKS library sits on top" (WCD:289); GKS to windows first, Tektronix later (SPEC:10, SPEC:105); "GKS output must never be turned into Tektronix bytes inside sintranx, or the other way round" (ANA:146); PLAN:22-23 native GKS "possibly as a high-level API that does not go through Tektronix codes". GPGS is NOT mentioned as a native API anywhere: it is a new item.
- 175B records already have GPGS shape: move, line to, polyline, polymarker, fill area, text, colour, line style, fill style, clip, clear (GLIB:106-118; WCD:240-243); space 2 = NDC 0..1 on the largest square, lower left, y up (WCD:234, WCD:541-543) = the same definition as GPGS NDC (p.2-2). 175B line styles 1-4 solid/dashed/dotted/dash-dot (WCD section 19) match GPGS 1,4,3,5 by name; GPGS 2 "endpoint" has no match; pattern lengths not compared.
- 175B lacks for GPGS: segments (1500-1577 reserved, not built), colour table (WCD section 17: GKS colour index refused, no table yet), hatch/pattern fill (refused, WCD section 19), arcs/ellipses (200-277 reserved), text size/rotation, 3D, tool-style input.
- Judgement: (a) is REQUIRED for NOTIS-BG and any existing binary; (b) only reaches re-linked or new programs and belongs on 175B as one more thin library next to GKS (b1/b4), never as a Tektronix layer. Building (b) before NOTIS-BG has been captured would build on guesses.

Conflict between sintranx docs: PLAN:36 (parked) puts a 1024x780 1-byte-per-pixel plane in SxConsole; SPEC:24-49 (newer) asks for a step list, not pixels. PLAN.md not updated.

## 3. Proposal: GPGS-like drawing on the step list (trade-offs, not a decision)

Direct mapping onto the Tektronix step list (SPEC:29-35: vector, point, text run + size, line style, beam mode, erase):
- LINE/LINI/TABL/TABI Ivis 0 -> no step (next start point); Ivis 1 -> vectors (a polyline step would cut size).
- Ivis 3/4/5 -> vector + Tektronix line style (5 styles, ESC a.. per ANA:24); exact GPGS-to-Tek code mapping not checked. Ivis 2 -> points (inferred).
- MARKER -> point or a few vectors; a marker step (kind, size) is cheaper and sharper.
- CHARC hardware -> text run with size; only 4 Tek sizes (ANA:23), no rotation/free size.
- CLRDEV -> erase. Clipping, window/viewport, transforms -> done in the caller before the step. CIRC/ELIP/CURV -> approximated vectors (as GPGS software, CIRAPR).
Needs more:
- POLY fill -> fill step (point list, even-odd as 175B record 5, WCD section 19); hatch/pattern -> expand to lines or a pattern step.
- Colour -> colour field + table (175B has a 32-bit colour field with kinds, WCD:251-253). LINWID -> width field.
- Text size/rotation/font -> richer text step or vectorised text.
- Retained segments (RETAIN, VISPIC, VXLAT, DELPIC, PRIPIC) -> steps grouped by segment id with visible/offset/priority, redraw from store. The Tek list is flat, append-only, cleared by ESC FF, so this is a second structure on top.
- Pick (REQHIT, NAME) -> hit-testing against segments; Tek has nothing. Pixel arrays -> pixel-block step (175B 500-502 designed, not built). 3D -> project in the caller; list stays 2D. Input -> 175B events (WCD:218-219); Tek GIN = one locator.
Fast native C API shape (inferred design):
1. One step type for both inputs (Tek decoder + native): MOVE, LINE, POLYLINE(n,points), POINTS, MARKER, FILL(n,points), TEXT(point,size,bytes), SET_STYLE, SET_COLOUR, SET_WIDTH, CLIP, ERASE, BEGIN/END_SEGMENT. Nearly the 175B list (GLIB:106-118); WCD:260-261 already says one drawing core draws batches and Tektronix. Reusing 175B opcode numbers where they overlap lets sintranx store a 175B batch with no translation.
2. Coordinates stored as integers (Tek 0..4095 x 0..3119) or 16.16 fixed NDC (175B form 2); callers may pass int16/int32 or float arrays, converted once at submit. Floats in the store break "same bytes, same picture" across machines; 175B chose fixed point for that reason (WCD:247, GLIB:75-85).
3. Batch submit: rt_draw_submit(ctx, const rt_step *steps, size_t n) or a packed byte batch like 175B; polylines of thousands of points in one step; validate whole batch first, all or nothing (WCD section 19).
4. Retained segments: seg_begin(id)/seg_end/seg_visible(id,on)/seg_offset(id,dx,dy) (= VXLAT, GPGS's only image transform)/seg_delete/seg_priority. Costs memory and a redraw rule; gains fast interactive programs without clear-and-redraw.
5. Change counter + copy-out as SPEC:38-40, for both inputs.
6. Optional GPGS-shaped C layer on top (like the official c_ binding, p.H-1): window/viewport, 4x4 matrix stack, clipping, arcs, software text and hatch, producing steps. Same names ease porting old GPGS code, but GPGS-F is NORSIGD property (LIB-MD:166-167): name reuse is Ronny's legal call, not a technical one.
Leave out (a suggestion): 3D, hidden lines, disc picture libraries, GRAPHISTO/SURRENDER, multi-window management (175B owns windows).
Trade-offs:
- steps = 175B records: one format, one core / library tied to sintranx numbering.
- separate format + converter in sintranx: library independent / two formats, two test sets.
- integer/fixed coords: exact, matches 175B / callers scale. Float: easy / rounding differs, tests cannot compare exactly.
- segments in the shared library: ndtermx gets them / decoder grows into a scene store. Segments only in sintranx (175B 1500-1577): library small / ndtermx has none.

## 4. Open questions for Ronny
1. Step list (SPEC) or pixel plane (PLAN:36) for the Tektronix output? Suggested: the step list, and updating PLAN.md.
2. Native GPGS: for new native programs only (b4), or old ND programs by re-linking (b1)? Do any old ND programs with object files call GPGS?
3. Should native steps share opcode numbers and fixed-point forms with the 175B drawing records?
4. Retained segments in the shared C library, or only in sintranx (175B 1500-1577)?
5. May a clean C reimplementation use GPGS routine names, given NORSIGD owns GPGS-F?
6. GPGS or GKS first for the native high-level layer? sintranx docs plan only GKS (WCD:96-99, WCD:289).
7. Which driver does NOTIS-BG use on the TDV 2200: 20 or 63? Decides whether TD720 extras are needed first. Settle by capturing NOTIS-BG on real SINTRAN in nd100x (ANA:159), or by searching BG-PR0-EN-C04:PROG for driver link names TX14 / TDGO (p.E-3) - not done.
8. Driver 63 says 522 x 336, ANA:66 says 720 x 336: which should the TDV mapping use? Needs the TD720 ROM.
