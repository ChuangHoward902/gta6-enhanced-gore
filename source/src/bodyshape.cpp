// Kerosene - Body Shape (0.10.0, Wardrobe > Body Shape): Jason's and Lucia's body sliders, body size, face shape,
// clothes fit and bounce.
//
// Credits. How all of this is done comes from the Modmee Character Editor by Modmee
// (github.com/Modmee/modmee-character-editor, GPL-3.0-or-later), used with its author's permission; Kerosene's code here
// is its own, written from that method. Modmee is built on the research and data of KLVS and Z-ROX (GPL-3.0-or-later),
// whose notice asks every work made from it to credit "KLVS and Z-ROX": the body-control store chain, the setter and
// the bone look-up are theirs. The game's own names of its body controls come from SixNG by holdmysocks, the library
// behind OpenVI by TheoBIET (GPL-3.0).
//
// How (game build 1.0.2.1 only; every routine's first bytes below were checked against game_scarlett_master.exe 1.0.2.1,
// PE timestamp 1794606036, before any code was written):
//   Body controls. A ped's body is shaped by named controls (fat and muscle per body part, breasts, hips...), each a
//   float in a parameter store. The store: the ped's ECS id (+0x9C) -> entity (0x04D9FA40) -> component slots picked
//   by three type indices (globals 0x0ABC3B18, 0x099A9FE8, 0x0A95DF30) -> store. Its controls: +0x20 a list of
//   12-byte entries {id, type, .., slot u16 at +0xA}, +0x50 their count, +0x68 the values by slot; body controls have
//   type 0x2DEEFADD. The game's setter 0x04F95310 (store, id, value) writes one. Many controls have a "more" and a
//   "less" input; one slider here drives both. Values are written on top of the character's own (read once, kept in
//   bodyshape.ini), and written again whenever the game puts its own back; a control the game keeps setting (one its
//   animation drives) is left to the game.
//   Size. Rows 1 and 2 of the ped's entity matrix (+0x40) hold "size - 1" in their spare w slots (+0x1C, +0x2C), and so
//   do three more matrices the ped owns (+0x28 -> +0x160 and +0x1E0, +0x38 -> +0x50). The game puts them back, so they
//   are held every frame. Never below the character's own size (Lucia 0.942).
//   Pose hook. The game poses a skeleton from an animation frame in one routine (0x04DA5740, three register
//   arguments, no stack arguments). Its first 19 bytes (eight pushes and a sub rsp) are replaced by a jump to a small
//   stub that runs them, the rest of the routine, then calls Kerosene with the skeleton. The stub lives in its own page
//   that is never freed, so a game thread can never fall into freed memory; an Insert reload or Unload only clears the
//   callback (and waits until no thread is inside it). The code is written while every other thread is suspended and
//   none is inside those bytes. In the callback, bone offsets go on top of the game's own pose, and the skeleton's
//   object-space transforms are rebuilt (0x04DA4DB0):
//     face shape   head bones moved and scaled (bone index 0x000746E0, world position 0x04FB4F10 and rotation
//                  0x05129280 to steer by the head's own directions);
//     bounce       breast and butt bones on a damped spring that follows the body;
//     clothes fit  a garment's own bones (gm_*) moved outward or inward from the body bone they hang on; build: upper
//                  arms and forearms lengthened along their own line;
//     standing     a body taller than the character's own would stand on bent knees (the game holds the hips at the
//                  rig's height): the root is lifted and the legs straightened so the feet stay where they were. The
//                  frame the skeleton was posed from is read from the pose job's registers (rsi, rdi at the call at
//                  0x048AB43B), and two more hooks of the same kind (the copy job 0x048ADB00, the pose job 0x048AB3F0)
//                  carry the lift into the copies hair, lashes and cloth are worked out from.
// What keeps it safe:
//   - Jason and Lucia only, never a model you became in Model Changer: adult bodies only. Size never goes below the character's
//     own, head and eye growth are capped, the game's head-scale control is never offered.
//   - game build 1.0.2.1 only (build stamp, image size, every routine's first bytes); a routine another mod already
//     changed is left alone, and only what needs it is switched off;
//   - every read and write of game memory and every game call is under SEH; a fault switches that part off for the
//     session and says so;
//   - nothing is written while every slider is at its start; Unload Kerosene puts the character's own body back.
#include "kerosene.h"

#include <atomic>
#include <cstring>
#include <map>
#include <set>

#if defined(_WIN32) && defined(_MSC_VER)
#include <intrin.h>
#include <tlhelp32.h>
#endif

namespace bodyshape {
namespace {

// ============================================================================================
//  What the sliders are
// ============================================================================================
enum Group { G_CHEST, G_BELLY, G_HIPS, G_LEGS, G_ARMS, G_BACK, G_COUNT };
const char* const kGroupName[G_COUNT] = {"Chest", "Belly & Waist", "Hips & Butt", "Legs", "Arms & Shoulders", "Back & Neck"};
const char* const kGroupDesc[G_COUNT] = {
    "Chest fat and muscle, breast size, height, spacing and roundness, cleavage, chest height.",
    "Belly fat, muscle and roundness, love handles.",
    "Hip fat, muscle, width and height; butt fat, muscle and size.",
    "Thigh and calf fat and muscle.",
    "Shoulder, upper arm and forearm fat and muscle, biceps, triceps.",
    "Back fat and muscle, neck fat and muscle."};

// kind 0: a shape control; 1: fat (Body Fat moves it with the rest); 2: muscle (Body Muscle moves it with the rest).
// more / less: the game's control ids for values above and below the character's own (less 0: one input only).
struct Control { const char* key; const char* label; int group; uint32_t more, less; int kind; };
const Control kControls[] = {
    {"chest_fat", "Chest Fat", G_CHEST, 0xFBC18785u, 0x47164EB7u, 1},
    {"chest_muscle", "Chest Muscle", G_CHEST, 0xF8CA1901u, 0, 2},
    {"breast_size", "Breast Size", G_CHEST, 0x377B0101u, 0x48F90678u, 0},
    {"breast_height", "Breast Height", G_CHEST, 0xF9BC636Eu, 0x12B6DD5Fu, 0},
    {"breast_spacing", "Breast Spacing", G_CHEST, 0xB3E7142Fu, 0x36C800C8u, 0},
    {"breast_round", "Breast Roundness", G_CHEST, 0x8A7D0C78u, 0xB2EFCB7Fu, 0},
    {"cleavage", "Cleavage", G_CHEST, 0xF9DC7B4Cu, 0xC7717EDFu, 0},
    {"chest_height", "Chest Height", G_CHEST, 0xA064C82Bu, 0x9B89A2B0u, 0},
    {"belly_fat", "Belly Fat", G_BELLY, 0xEFC858C0u, 0x74A5940Eu, 1},
    {"belly_muscle", "Belly Muscle", G_BELLY, 0x860A629Au, 0, 2},
    {"belly_round", "Belly Roundness", G_BELLY, 0xA1AEDE2Au, 0, 0},
    {"love_handles", "Love Handles", G_BELLY, 0xB0C81E7Fu, 0x9FFEC641u, 1},
    {"love_handles_muscle", "Love Handles Muscle", G_BELLY, 0x3F088CD7u, 0, 2},
    {"hip_fat", "Hip Fat", G_HIPS, 0x0978BF99u, 0x596B89F1u, 1},
    {"hip_muscle", "Hip Muscle", G_HIPS, 0xFC1AAED3u, 0, 2},
    {"hip_width", "Hip Width", G_HIPS, 0x6C83D62Bu, 0, 0},
    {"hip_height", "Hip Height", G_HIPS, 0xA64A2B22u, 0xEE16A69Cu, 0},
    {"butt_fat", "Butt Fat", G_HIPS, 0xB65F7951u, 0x1D70BFC2u, 1},
    {"butt_muscle", "Butt Muscle", G_HIPS, 0x2267FEEBu, 0, 2},
    {"butt_size", "Butt Size", G_HIPS, 0x5A502AE2u, 0, 0},
    {"thigh_fat", "Thigh Fat", G_LEGS, 0x525A6395u, 0x7636CA63u, 1},
    {"thigh_muscle", "Thigh Muscle", G_LEGS, 0x9E37DC2Eu, 0, 2},
    {"calf_fat", "Calf Fat", G_LEGS, 0x4C92B04Au, 0xB3925C52u, 1},
    {"calf_muscle", "Calf Muscle", G_LEGS, 0x798AA11Fu, 0, 2},
    {"shoulder_fat", "Shoulder Fat", G_ARMS, 0x6D8264CAu, 0xFB039566u, 1},
    {"shoulder_muscle", "Shoulder Muscle", G_ARMS, 0xAB82DA7Bu, 0, 2},
    {"upper_arm_fat", "Upper Arm Fat", G_ARMS, 0xC8A41369u, 0x5A7029E5u, 1},
    {"upper_arm_muscle", "Upper Arm Muscle", G_ARMS, 0x37657A6Bu, 0, 2},
    {"biceps", "Biceps", G_ARMS, 0xC0FD5915u, 0, 2},
    {"triceps", "Triceps", G_ARMS, 0xA981E727u, 0, 2},
    {"forearm_fat", "Forearm Fat", G_ARMS, 0x7E5F130Bu, 0x49C5AC98u, 1},
    {"forearm_muscle", "Forearm Muscle", G_ARMS, 0x33C4E1EAu, 0, 2},
    {"back_fat", "Back Fat", G_BACK, 0x722B3991u, 0xE79422CFu, 1},
    {"back_muscle", "Back Muscle", G_BACK, 0x083E8443u, 0, 2},
    {"neck_fat", "Neck Fat", G_BACK, 0x334633C1u, 0xEFC4DBFFu, 1},
    {"neck_muscle", "Neck Muscle", G_BACK, 0x97D111CFu, 0, 2},
};
constexpr int NC = int(sizeof kControls / sizeof kControls[0]);
constexpr float kCtlMin = -0.5f, kCtlMax = 1.5f;    // a control's value is kept inside this
constexpr float kMaxSize = 1.25f;                   // the largest body size (the floor is the character's own)

// Face shape: head bones moved or scaled. Kinds: scale along the head's side / up / forward / all axes, move sideways
// (mirrored on the right), up, forward, back. lo / hi in the bone's units (scale share or metres). Adults only: the
// head and the eyes can only grow a little (0.10 and 0.12), and with the size floor no child-like proportions can be
// made. Don't widen these.
enum FaceKind { F_SIDE, F_UP, F_FWD, F_ALL, F_MSIDE, F_MUP, F_MFWD, F_MBACK };
struct FaceCtl { const char* key; const char* label; int section; const char* bone[2]; int kind; float lo, hi; bool random; };
enum FaceSection { S_HEAD, S_JAW, S_CHEEKS, S_EYES, S_EARS, S_NECK, S_COUNT };
const char* const kFaceSection[S_COUNT] = {"Head", "Jaw & Chin", "Cheeks", "Eyes", "Ears", "Teeth & Neck"};
const FaceCtl kFace[] = {
    {"head_w", "Head Width", S_HEAD, {"bm_head", nullptr}, F_SIDE, -0.15f, 0.10f, true},
    {"head_h", "Head Height", S_HEAD, {"bm_head", nullptr}, F_UP, -0.15f, 0.10f, true},
    {"head_d", "Head Depth", S_HEAD, {"bm_head", nullptr}, F_FWD, -0.15f, 0.10f, true},
    {"occ", "Back of the Head", S_HEAD, {"bm_occipitalis", nullptr}, F_MBACK, -0.010f, 0.012f, true},
    {"jaw_s", "Jaw Size", S_JAW, {"fb_jaw", nullptr}, F_ALL, -0.12f, 0.12f, true},
    {"jaw_w", "Jaw Width", S_JAW, {"fb_jaw", nullptr}, F_SIDE, -0.25f, 0.25f, true},
    {"jaw_f", "Jaw Forward", S_JAW, {"fb_jaw", nullptr}, F_MFWD, -0.012f, 0.012f, true},
    {"jaw_u", "Jaw Height", S_JAW, {"fb_jaw", nullptr}, F_MUP, -0.012f, 0.012f, true},
    {"chin_s", "Chin Size", S_JAW, {"bm_chin", nullptr}, F_ALL, -0.30f, 0.30f, true},
    {"chin_w", "Chin Width", S_JAW, {"bm_chin", nullptr}, F_SIDE, -0.30f, 0.30f, true},
    {"chin_f", "Chin Forward", S_JAW, {"bm_chin", nullptr}, F_MFWD, -0.012f, 0.012f, true},
    {"chin_u", "Chin Height", S_JAW, {"bm_chin", nullptr}, F_MUP, -0.012f, 0.012f, true},
    {"cheek_s", "Cheek Fullness", S_CHEEKS, {"bm_l_cheek", "bm_r_cheek"}, F_ALL, -0.30f, 0.30f, true},
    {"cheek_o", "Cheeks Out", S_CHEEKS, {"bm_l_cheek", "bm_r_cheek"}, F_MSIDE, -0.010f, 0.010f, true},
    {"cheek_u", "Cheek Height", S_CHEEKS, {"bm_l_cheek", "bm_r_cheek"}, F_MUP, -0.010f, 0.010f, true},
    {"eye_s", "Eye Size", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_ALL, -0.12f, 0.12f, true},
    {"eye_o", "Eye Spacing", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_MSIDE, -0.004f, 0.004f, true},
    {"eye_u", "Eye Height", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_MUP, -0.004f, 0.004f, true},
    {"eye_f", "Eye Depth", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_MFWD, -0.004f, 0.004f, true},
    {"iris_s", "Iris Size", S_EYES, {"fb_l_iris", "fb_r_iris"}, F_ALL, -0.25f, 0.25f, false},
    {"pupil_s", "Pupil Size", S_EYES, {"fb_l_pupil", "fb_r_pupil"}, F_ALL, -0.50f, 0.80f, false},
    {"ear_s", "Ear Size", S_EARS, {"earrig_l_canal", "earrig_r_canal"}, F_ALL, -0.25f, 0.30f, true},
    {"ear_o", "Ears Out", S_EARS, {"earrig_l_canal", "earrig_r_canal"}, F_MSIDE, -0.008f, 0.008f, true},
    {"ear_u", "Ear Height", S_EARS, {"earrig_l_canal", "earrig_r_canal"}, F_MUP, -0.008f, 0.008f, true},
    {"ear_lobe", "Earlobe Size", S_EARS, {"earrig_l_lobe", "earrig_r_lobe"}, F_ALL, -0.40f, 0.60f, true},
    {"ear_top_u", "Ear Tips Height", S_EARS, {"earrig_l_top", "earrig_r_top"}, F_MUP, -0.006f, 0.008f, true},
    {"ear_top_o", "Ear Tips Out", S_EARS, {"earrig_l_top", "earrig_r_top"}, F_MSIDE, -0.006f, 0.008f, true},
    {"teeth_s", "Teeth Size", S_NECK, {"fb_teeth_root_top", "fb_teeth_root_bot"}, F_ALL, -0.12f, 0.15f, false},
    {"throat", "Throat", S_NECK, {"bm_throat2", nullptr}, F_MFWD, -0.008f, 0.010f, true},
    {"neck_w", "Neck Sides", S_NECK, {"bm_l_mastoid2", "bm_r_mastoid2"}, F_MSIDE, -0.008f, 0.010f, true},
};
constexpr int NF = int(sizeof kFace / sizeof kFace[0]);

// Clothes fit, in centimetres: a garment's own bones move outward (or inward) from the body. The last two move body
// bones along their own line (shoulder width, arm length), only longer.
struct FitCtl { const char* key; const char* label; const char* desc; float lo; };
const FitCtl kFit[] = {
    {"chest", "Clothes at the Chest", "Moves the clothes away from the body (or onto it) around the chest.", -6.f},
    {"waist", "Clothes at the Waist", "Around the waist and belly.", -6.f},
    {"hips", "Clothes at the Hips", "Around the hips and the butt.", -6.f},
    {"legs", "Clothes at the Legs", "Around the thighs and knees.", -6.f},
    {"shoulders", "Clothes at the Shoulders", "Around the shoulders and the neck.", -6.f},
    {"bust", "Bust of the Clothes", "The cups of a bra or a top's bust.", -6.f},
    {"shoulder_w", "Shoulder Width", "Each shoulder further out: the body and what's worn on it move together.", 0.f},
    {"arm_len", "Arm Length", "Longer arms: the body and what's worn on it move together.", 0.f},
};
constexpr int NFIT = int(sizeof kFit / sizeof kFit[0]);
constexpr int kFitAxial = 6;     // groups from here on move along the bone
constexpr float kFitHi = 10.f;   // centimetres
struct FitBone { const char* name; int grp; };
const FitBone kFitBones[] = {
    {"gm_bra_c_spine4_c", 5}, {"gm_bra_l_breast01_c", 5}, {"gm_bra_l_breast02_c", 5}, {"gm_bra_l_breast02_i", 5},
    {"gm_bra_l_breast02_o", 5}, {"gm_bra_l_breast03_c", 5}, {"gm_bra_l_breast03_i", 5}, {"gm_bra_l_breast03_o", 5},
    {"gm_bra_l_breast04_c", 5}, {"gm_bra_l_breast04_i", 5}, {"gm_bra_l_strap01_c", 5}, {"gm_bra_r_breast01_c", 5},
    {"gm_bra_r_breast02_c", 5}, {"gm_bra_r_breast02_i", 5}, {"gm_bra_r_breast02_o", 5}, {"gm_bra_r_breast03_c", 5},
    {"gm_bra_r_breast03_i", 5}, {"gm_bra_r_breast03_o", 5}, {"gm_bra_r_breast04_c", 5}, {"gm_bra_r_breast04_i", 5},
    {"gm_bra_r_strap01_c", 5},
    {"gm_l01_c_pelvis_cb", 2}, {"gm_l01_c_pelvis_cf", 2}, {"gm_l01_c_pelvis_cm", 2}, {"gm_l01_c_pelvis_l", 2},
    {"gm_l01_c_pelvis_lb", 2}, {"gm_l01_c_pelvis_lf", 2}, {"gm_l01_c_pelvis_r", 2}, {"gm_l01_c_pelvis_rb", 2},
    {"gm_l01_c_pelvis_rf", 2},
    {"gm_l01_c_spine0_cb", 1}, {"gm_l01_c_spine0_cf", 1}, {"gm_l01_c_spine0_l", 1}, {"gm_l01_c_spine0_lb", 1},
    {"gm_l01_c_spine0_lf", 1}, {"gm_l01_c_spine0_r", 1}, {"gm_l01_c_spine0_rb", 1}, {"gm_l01_c_spine0_rf", 1},
    {"gm_l01_c_spine1_cb", 1}, {"gm_l01_c_spine1_cf", 1}, {"gm_l01_c_spine1_l", 1}, {"gm_l01_c_spine1_lb", 1},
    {"gm_l01_c_spine1_lf", 1}, {"gm_l01_c_spine1_r", 1}, {"gm_l01_c_spine1_rb", 1}, {"gm_l01_c_spine1_rf", 1},
    {"gm_l01_l_knee_cb", 3}, {"gm_l01_l_knee_cf", 3}, {"gm_l01_l_knee_i", 3}, {"gm_l01_l_knee_o", 3},
    {"gm_l01_l_thigh01_cb", 3}, {"gm_l01_l_thigh01_cf", 3}, {"gm_l01_l_thigh01_i", 3}, {"gm_l01_l_thigh01_o", 3},
    {"gm_l01_l_thigh02_cb", 3}, {"gm_l01_l_thigh02_cf", 3}, {"gm_l01_l_thigh02_i", 3}, {"gm_l01_l_thigh02_o", 3},
    {"gm_l01_l_thighbutt_cb", 2},
    {"gm_l01_r_knee_cb", 3}, {"gm_l01_r_knee_cf", 3}, {"gm_l01_r_knee_i", 3}, {"gm_l01_r_knee_o", 3},
    {"gm_l01_r_thigh01_cb", 3}, {"gm_l01_r_thigh01_cf", 3}, {"gm_l01_r_thigh01_i", 3}, {"gm_l01_r_thigh01_o", 3},
    {"gm_l01_r_thigh02_cb", 3}, {"gm_l01_r_thigh02_cf", 3}, {"gm_l01_r_thigh02_i", 3}, {"gm_l01_r_thigh02_o", 3},
    {"gm_l01_r_thighbutt_cb", 2},
    {"gm_u01_c_neck1_cb", 4}, {"gm_u01_c_neck1_cf", 4}, {"gm_u01_c_neck1_lb", 4}, {"gm_u01_c_neck1_lf", 4},
    {"gm_u01_c_neck1_rb", 4}, {"gm_u01_c_neck1_rf", 4},
    {"gm_u01_c_pelvis_cb", 2}, {"gm_u01_c_pelvis_cf", 2}, {"gm_u01_c_pelvis_l", 2}, {"gm_u01_c_pelvis_lb", 2},
    {"gm_u01_c_pelvis_lf", 2}, {"gm_u01_c_pelvis_r", 2}, {"gm_u01_c_pelvis_rb", 2}, {"gm_u01_c_pelvis_rf", 2},
    {"gm_u01_c_spine0_cb", 1}, {"gm_u01_c_spine0_cf", 1}, {"gm_u01_c_spine0_l", 1}, {"gm_u01_c_spine0_lb", 1},
    {"gm_u01_c_spine0_lf", 1}, {"gm_u01_c_spine0_r", 1}, {"gm_u01_c_spine0_rb", 1}, {"gm_u01_c_spine0_rf", 1},
    {"gm_u01_c_spine1_cb", 1}, {"gm_u01_c_spine1_cf", 1}, {"gm_u01_c_spine1_l", 1}, {"gm_u01_c_spine1_lb", 1},
    {"gm_u01_c_spine1_lf", 1}, {"gm_u01_c_spine1_r", 1}, {"gm_u01_c_spine1_rb", 1}, {"gm_u01_c_spine1_rf", 1},
    {"gm_u01_c_spine3_cb", 0}, {"gm_u01_c_spine3_cf", 0}, {"gm_u01_c_spine3_l", 0}, {"gm_u01_c_spine3_lb", 0},
    {"gm_u01_c_spine3_lf", 0}, {"gm_u01_c_spine3_r", 0}, {"gm_u01_c_spine3_rb", 0}, {"gm_u01_c_spine3_rf", 0},
    {"gm_u01_c_spine4_cb", 0}, {"gm_u01_c_spine4_cf", 0}, {"gm_u01_c_spine4_lb", 0}, {"gm_u01_c_spine4_lf", 0},
    {"gm_u01_c_spine4_rb", 0}, {"gm_u01_c_spine4_rf", 0},
    {"gm_u01_c_spine5_cb", 0}, {"gm_u01_c_spine5_cf", 0}, {"gm_u01_c_spine5_lb", 0}, {"gm_u01_c_spine5_lf", 0},
    {"gm_u01_c_spine5_rb", 0}, {"gm_u01_c_spine5_rf", 0},
    {"gm_u01_c_thigh01_cb", 3}, {"gm_u01_c_thigh01_cf", 3}, {"gm_u01_c_trap", 4},
    {"gm_u01_l_armpit", 0}, {"gm_u01_l_delt_b", 4}, {"gm_u01_l_delt_f", 4}, {"gm_u01_l_delt_o", 4},
    {"gm_u01_l_thigh01_cb", 3}, {"gm_u01_l_thigh01_cf", 3}, {"gm_u01_l_thigh01_o", 3}, {"gm_u01_l_trap", 4},
    {"gm_u01_r_armpit", 0}, {"gm_u01_r_delt_b", 4}, {"gm_u01_r_delt_f", 4}, {"gm_u01_r_delt_o", 4},
    {"gm_u01_r_thigh01_cb", 3}, {"gm_u01_r_thigh01_cf", 3}, {"gm_u01_r_thigh01_o", 3}, {"gm_u01_r_trap", 4},
    {"skel_l_upperarm", 6}, {"skel_r_upperarm", 6},
    {"skel_l_forearm", 7}, {"skel_r_forearm", 7}, {"skel_l_hand", 7}, {"skel_r_hand", 7},
};
constexpr int NFB = int(sizeof kFitBones / sizeof kFitBones[0]);

// Bounce: 0 is the game's own motion.
struct BounceCtl { const char* key; const char* label; const char* desc; float hi, def; };
const BounceCtl kBounce[] = {
    {"breast", "Breast Bounce", "Breasts bounce as the body moves (0: the game's own motion). Clothing moves with "
                                "them.", 200.f, 0.f},
    {"butt", "Butt Bounce", "The butt bounces as the body moves (0: the game's own motion). Clothing moves with it.", 200.f, 0.f},
    {"soft", "Bounce Softness", "How slowly it swings: higher is softer and slower.", 100.f, 50.f},
    {"settle", "Bounce Settling", "How long it keeps swinging after a move: higher swings on for longer.", 100.f, 50.f},
};
const char* const kBounceBone[2][2] = {{"sec_l_full_breast", "sec_r_full_breast"}, {"bm_l_butt", "bm_r_butt"}};

// ============================================================================================
//  Each character's choices (Kerosene\bodyshape.ini)
// ============================================================================================
enum Who { JASON = 0, LUCIA = 1 };
constexpr uint32_t kJasonHash = 0x072B3FF4u, kLuciaHash = 0xD058819Fu;
struct Shape {
    float body[NC] = {};       // percent: + the "more" input, - the "less" input
    float size = 100.f;        // percent of the character's own size (never below 100)
    float face[NF] = {};       // percent of the control's range, -100 .. 100
    float fit[NFIT] = {};      // centimetres
    float bounce[4] = {0.f, 0.f, 50.f, 50.f};
    bool stand = true;         // a taller body stands on straight legs
    std::map<uint32_t, float> base;  // the character's own control values, read before anything was written
    float own = 0.f;           // the character's own size factor (0: not read yet)
};
Shape g_s[2];
int g_who = -1;                // whose body is on screen now: JASON, LUCIA, or -1 (none: another model, no game)
Shape& cur() { return g_s[g_who == JASON ? JASON : LUCIA]; }
const char* whoKey(int w) { return w == JASON ? "jason" : "lucia"; }
const char* whoName(int w) { return w == JASON ? "Jason" : "Lucia"; }
bool g_loaded = false, g_dirtySave = false;
double g_saveAt = 0;
float g_macro[2] = {};         // the Body Fat and Body Muscle rows (an average, set from the controls when a page opens)
int g_root = -1, g_groupMenu[G_COUNT] = {}, g_faceMenu = -1, g_faceSect[S_COUNT] = {}, g_fitMenu = -1, g_bounceMenu = -1;
bool g_faceDirty = true, g_fitDirty = true, g_bounceDirty = true, g_bodyDirty = true;

std::wstring iniPath() { return util::dataDir() + L"bodyshape.ini"; }

void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    if (!ini.load(iniPath())) return;
    for (int w = 0; w < 2; ++w) {
        Shape& s = g_s[w];
        const std::string p = std::string(whoKey(w)) + ".";
        for (int i = 0; i < NC; ++i) s.body[i] = std::min(150.f, std::max(-100.f, ini.getf(p + "body." + kControls[i].key, 0.f)));
        s.size = std::min(200.f, std::max(100.f, ini.getf(p + "size", 100.f)));
        for (int i = 0; i < NF; ++i) s.face[i] = std::min(100.f, std::max(-100.f, ini.getf(p + "face." + kFace[i].key, 0.f)));
        for (int i = 0; i < NFIT; ++i) s.fit[i] = std::min(kFitHi, std::max(kFit[i].lo, ini.getf(p + "fit." + kFit[i].key, 0.f)));
        for (int i = 0; i < 4; ++i) s.bounce[i] = std::min(kBounce[i].hi, std::max(0.f, ini.getf(p + "bounce." + kBounce[i].key, kBounce[i].def)));
        s.stand = ini.geti(p + "stand", 1) != 0;
        const float own = ini.getf(p + "own_size", 0.f);
        s.own = std::isfinite(own) && own > 0.8f && own < 1.25f ? own : 0.f;
        const std::string bp = p + "base.";
        for (const auto& kv : ini.kv) {
            if (kv.first.compare(0, bp.size(), bp) != 0) continue;
            const uint32_t id = uint32_t(strtoul(kv.first.c_str() + bp.size(), nullptr, 16));
            const float v = strtof(kv.second.c_str(), nullptr);
            if (id && std::isfinite(v) && s.base.size() < 4096) s.base[id] = std::min(kCtlMax, std::max(kCtlMin, v));
        }
    }
}

void save() {
    util::Ini ini;
    auto num = [](float v) { char b[32]; snprintf(b, sizeof b, "%g", double(v)); return std::string(b); };
    for (int w = 0; w < 2; ++w) {
        const Shape& s = g_s[w];
        const std::string p = std::string(whoKey(w)) + ".";
        for (int i = 0; i < NC; ++i) if (s.body[i] != 0) ini.set(p + "body." + kControls[i].key, num(s.body[i]));
        if (s.size != 100.f) ini.set(p + "size", num(s.size));
        for (int i = 0; i < NF; ++i) if (s.face[i] != 0) ini.set(p + "face." + kFace[i].key, num(s.face[i]));
        for (int i = 0; i < NFIT; ++i) if (s.fit[i] != 0) ini.set(p + "fit." + kFit[i].key, num(s.fit[i]));
        for (int i = 0; i < 4; ++i) if (s.bounce[i] != kBounce[i].def) ini.set(p + "bounce." + kBounce[i].key, num(s.bounce[i]));
        if (!s.stand) ini.seti(p + "stand", 0);
        if (s.own > 0) ini.set(p + "own_size", num(s.own));
        for (const auto& b : s.base) { char k[16]; snprintf(k, sizeof k, "%08X", b.first); ini.set(p + "base." + k, num(b.second)); }
    }
    if (!ini.save(iniPath(), "# Kerosene Body Shape (Wardrobe > Body Shape): what you set for Jason and Lucia.\n"
                             "# base.* are the character's own body values, read before anything was changed: delete this file to start over.\n"))
        util::log("bodyshape: could not write bodyshape.ini");
}
void touch() {
    failsafe::beforeChange("Body Shape");  // 0.12.0: the lead's restore point, before their first change (a flag check after that)
    g_dirtySave = true;
    g_saveAt = util::now() + 1.0;
}

bool anyBody(const Shape& s) { for (float v : s.body) if (v != 0) return true; return false; }
bool anyFace(const Shape& s) { for (float v : s.face) if (v != 0) return true; return false; }
bool anyFit(const Shape& s) { for (float v : s.fit) if (v != 0) return true; return false; }
bool anyBounce(const Shape& s) { return s.bounce[0] > 0 || s.bounce[1] > 0; }
bool anyActive(const Shape& s) { return anyBody(s) || s.size > 100.f || anyFace(s) || anyFit(s) || anyBounce(s); }
float faceValue(int i, float pct) { return pct >= 0 ? pct / 100.f * kFace[i].hi : -pct / 100.f * kFace[i].lo; }

// ============================================================================================
//  The game (build 1.0.2.1, MSVC builds only)
// ============================================================================================
bool g_simOn = false;          // the simulator: the menu acts as if the game were there (no game access)
int g_simWho = LUCIA;
std::string g_why;             // why the body controls can't run ("" when they can)
std::string g_poseWhy;         // why face / fit / bounce / standing can't run
int g_state = 0;               // 0 not checked, 1 usable, -1 not usable

#if defined(_WIN32) && defined(_MSC_VER)
constexpr uint32_t kImageSize = 0x0B06D000u;
constexpr uint32_t kEntityFromId = 0x04D9FA40, kSetParam = 0x04F95310;
constexpr uint32_t kBoneIndex = 0x000746E0, kSkelUpdate = 0x04DA4DB0, kSkelPose = 0x04DA5740;
constexpr uint32_t kWorldPos = 0x04FB4F10, kWorldRot = 0x05129280;
constexpr uint32_t kCopyJob = 0x048ADB00, kPoseJob = 0x048AB3F0, kPoseJobRet = 0x048AB43B;
constexpr uint32_t kRecord = 0x050B59F0;
constexpr uint32_t kType3 = 0x0ABC3B18, kType1 = 0x099A9FE8, kType2 = 0x0A95DF30;
constexpr uint32_t kBodyDof = 0x2DEEFADD;
constexpr size_t kEcsOff = 0x9C;
struct Sig { uint32_t rva; uint8_t n; uint8_t b[24]; };
const Sig kCoreSigs[] = {
    {kEntityFromId, 16, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x09, 0x48, 0x8B}},
    {kSetParam, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58}},
};
const Sig kPoseSigs[] = {
    {kBoneIndex, 24, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38,
                      0x4C, 0x63, 0x69, 0x14, 0x45, 0x31, 0xE4, 0x4D}},
    {kSkelUpdate, 16, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x8B, 0x81, 0xD4, 0x01, 0x00, 0x00, 0x85, 0xC0, 0x7E, 0x4A}},
    {kWorldPos, 16, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xF8, 0xFF}},
    {kWorldRot, 16, {0x56, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0xC5, 0x78, 0x29, 0x8C, 0x24, 0x80, 0x00}},
};
// The hooked routines' first whole instructions (what the stub runs before jumping on).
const Sig kPoseRoutine = {kSkelPose, 19, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x28, 0x01, 0x00, 0x00}};
const Sig kCopyRoutine = {kCopyJob, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38}};
// Brings somebody's record, what every shader that draws them is handed, up to date: (record, ped object). Once a frame for
// everybody drawn, on the game's threads.
const Sig kRecordRoutine = {kRecord, 15, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x08, 0x01, 0x00, 0x00}};
const Sig kPoseJobRoutine = {kPoseJob, 15, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x41, 0x40}};

uintptr_t g_base = 0;

bool peek(uintptr_t a, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> bool rd(uintptr_t a, T& v) { return a > 0x10000 && peek(a, &v, sizeof(T)); }
bool readable(uintptr_t a, size_t n) { return n && util::readable(a, n); }  // (VirtualQuery took up to 3 ms on Vodka: util.cpp)
bool inImage(uintptr_t a) { return a >= g_base && a < g_base + kImageSize; }
bool sigOk(const Sig& s) {
    uint8_t now[24] = {};
    return g_base && peek(g_base + s.rva, now, s.n) && memcmp(now, s.b, s.n) == 0;
}
// For a routine this only calls: the layer may have one of its own there (LARP_RECOMP in larp and Vodka: E9 rel32, then
// traps or NOPs over the rest of its first instructions). The game calls it the same way, and the rest is still the build's.
bool callable(const Sig& s) {
    if (sigOk(s)) return true;
    uint8_t now[24] = {};
    if (!g_base || !peek(g_base + s.rva, now, s.n) || now[0] != 0xE9) return false;
    size_t i = 5;
    while (i < s.n && (now[i] == 0xCC || now[i] == 0x90)) ++i;
    if (i + 4 > s.n || memcmp(now + i, s.b + i, s.n - i) != 0) return false;
    util::log("bodyshape: the routine at RVA %08X is the layer's own; the rest matches, accepted", s.rva);
    return true;
}
bool writeFloat(uintptr_t a, float v, bool asked = false) {  // asked: what this page is; that takes about a millisecond
    if (!asked && !readable(a, 4)) return false;
    __try {
        *reinterpret_cast<volatile float*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    bool native = false;
    if (!g_base || !readable(g_base, 0x400)) {
        g_why = "the game image can't be read";
        return false;
    }
    if (!thisGame(g_base, &native)) {
        g_why = "needs game build 1.0.2.1";
        return false;
    }
    if (native) util::log("bodyshape: a native version of the game");
    for (const Sig& s : kCoreSigs)
        if (!callable(s)) {
            g_why = "the game's body-shape routines aren't where 1.0.2.1 has them";
            util::log("bodyshape: locked: the bytes at RVA %08X don't match", s.rva);
            return false;
        }
    g_poseWhy.clear();
    for (const Sig& s : kPoseSigs)
        if (!callable(s)) {
            g_poseWhy = "the game's skeleton routines aren't where 1.0.2.1 has them";
            util::log("bodyshape: face, fit, bounce and standing locked: the bytes at RVA %08X don't match", s.rva);
            break;
        }
    g_state = 1;
    util::log("bodyshape: bound (image %llX)%s", (unsigned long long)g_base, g_poseWhy.empty() ? "" : "; pose features off");
    return true;
}

// ---- body controls ------------------------------------------------------------------------
std::atomic<bool> g_coreFault{false};
uintptr_t guardedEntity(uint32_t id) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uint32_t)>(g_base + kEntityFromId)(id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_coreFault = true;
        return 0;
    }
}
bool guardedSet(uintptr_t store, uint32_t id, float v) {
    __try {
        reinterpret_cast<void (*)(uintptr_t, uint32_t, float)>(g_base + kSetParam)(store, id, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_coreFault = true;
        return false;
    }
}
// A component of an object by its type: six candidate slots at +0x18 + type * 6, 0x1E meaning none; the slot's
// pointer is at +0xA0 + slot * 8.
uintptr_t component(uintptr_t obj, size_t type) {
    for (int k = 0; k < 6; ++k) {
        uint8_t s = 0;
        if (!rd(obj + 0x18 + type * 6 + k, s)) return 0;
        if (s != 0x1E) {
            uintptr_t v = 0;
            return rd(obj + 0xA0 + size_t(s) * 8, v) ? v : 0;
        }
    }
    return 0;
}
uintptr_t storeOf(uintptr_t ped) {
    uint32_t ecs = 0;
    if (!ped || !rd(ped + kEcsOff, ecs) || !ecs) return 0;
    const uintptr_t ent = guardedEntity(ecs);
    uint8_t t3 = 0, t1 = 0, t2 = 0;
    if (!ent || !rd(g_base + kType3, t3) || !rd(g_base + kType1, t1) || !rd(g_base + kType2, t2)) return 0;
    const uintptr_t x = component(ent, t3);
    uintptr_t obj = 0, c = 0, s = 0;
    if (!x || !rd(x + 8, obj) || !obj) return 0;
    const uintptr_t a = component(obj, t1);
    uint8_t i = 0xFF;
    if (!a || !rd(a + 0x18, c) || !c || !rd(c + 0xC0 + t2, i) || i == 0xFF || !rd(c + 0x10 + size_t(i) * 8, s)) return 0;
    return s;
}
struct Dof { uint32_t id; float value; bool has; };
void dofsOf(uintptr_t s, std::vector<Dof>& out) {
    out.clear();
    uintptr_t list = 0, frame = 0;
    uint32_t n = 0;
    if (!s || !rd(s + 0x20, list) || !rd(s + 0x50, n) || n == 0 || n > 50000) return;
    rd(s + 0x68, frame);
    for (uint32_t k = 0; k < n; ++k) {
        uint32_t id = 0, ty = 0;
        uint16_t slot = 0;
        if (!rd(list + k * 12, id) || !rd(list + k * 12 + 4, ty) || !rd(list + k * 12 + 0xA, slot)) break;
        if (ty != kBodyDof) continue;
        Dof d{id, 0.f, false};
        if (frame) d.has = rd(frame + size_t(slot) * 4, d.value) && std::isfinite(d.value);
        out.push_back(d);
    }
}

// ---- size ---------------------------------------------------------------------------------
// The four matrices that hold the size; only the ones that look like the ped's (same place, a size pair) are written.
bool sizeSet(uintptr_t ped, float want, float* old = nullptr, bool quick = false) {  // quick: without asking for each page first
    float pm[16];
    if (!ped || !peek(ped + 0x40, pm, sizeof pm)) return false;
    uintptr_t oa = 0, ob = 0;
    rd(ped + 0x28, oa);
    rd(ped + 0x38, ob);
    const uintptr_t mats[4] = {ped + 0x40, oa > 0x10000 ? oa + 0x160 : 0, oa > 0x10000 ? oa + 0x1E0 : 0, ob > 0x10000 ? ob + 0x50 : 0};
    bool wrote = false;
    for (int k = 0; k < 4; ++k) {
        float m[16];
        if (!mats[k] || (!quick && !readable(mats[k], sizeof m)) || !peek(mats[k], m, sizeof m)) continue;
        const float w1 = m[7], w2 = m[11];
        if (!std::isfinite(w1) || !std::isfinite(w2) || std::fabs(w1) > 0.3f || std::fabs(w2) > 0.3f || std::fabs(w1 - w2) > 1e-5f) continue;
        if (std::fabs(m[12] - pm[12]) > 1.f || std::fabs(m[13] - pm[13]) > 1.f || std::fabs(m[14] - pm[14]) > 1.f) continue;
        if (k == 0 && old) *old = w1;
        if (std::fabs(w1 - want) < 1e-5f) continue;
        if (writeFloat(mats[k] + 0x1C, want, quick) && writeFloat(mats[k] + 0x2C, want, quick)) wrote = true;
    }
    return wrote;
}
float sizeNow(uintptr_t ped) {
    float m[16];
    if (!ped || !peek(ped + 0x40, m, sizeof m) || !std::isfinite(m[7]) || std::fabs(m[7]) > 0.3f || std::fabs(m[7] - m[11]) > 1e-5f) return 0.f;
    return 1.f + m[7];
}

// ============================================================================================
//  The pose hook
// ============================================================================================
constexpr uint64_t kPoseMagic = 0x3145534F504F524Bull;     // "KROPOSE1"
constexpr uint64_t kCopyMagic = 0x3259504F434F524Bull;     // "KROCOPY2"
constexpr uint64_t kPoseJobMagic = 0x33424F4A504F524Bull;  // "KROPJOB3"
constexpr uint64_t kRecordMagic = 0x34454345524F524Bull;   // "KRORECE4"
struct Hook {
    uint64_t magic;
    uint64_t target;
    void* volatile cb;          // void (*)(uintptr_t first argument), or null
    volatile LONG busy;         // threads inside the callback
    uint32_t installed;
    uint8_t saved[24];
    uint64_t tramp;             // address of tramp (for the stub's indirect call)
    RUNTIME_FUNCTION rf;
    uint8_t unwind[12];
    uint8_t stub[0x60];
    uint8_t trampCode[0x40];
};
struct HookSite { const char* what; const char* env; uint64_t magic; const Sig* sig; Hook* h; void* mine = nullptr; };  // mine: the callback of this Kerosene
HookSite g_sites[4] = {
    {"pose", "KEROSENE_POSE_HOOK", kPoseMagic, &kPoseRoutine, nullptr},
    {"copy job", "KEROSENE_COPY_HOOK", kCopyMagic, &kCopyRoutine, nullptr},
    {"pose job", "KEROSENE_POSEJOB_HOOK", kPoseJobMagic, &kPoseJobRoutine, nullptr},
    {"record", "KEROSENE_RECORD_HOOK", kRecordMagic, &kRecordRoutine, nullptr},
};
enum { H_POSE, H_COPY, H_POSEJOB, H_RECORD };

void emit(uint8_t*& p, std::initializer_list<uint8_t> b) { for (uint8_t x : b) *p++ = x; }
void rel32(uint8_t*& p, const volatile void* target) {
    const int32_t r = int32_t(reinterpret_cast<intptr_t>(const_cast<void*>(target)) - reinterpret_cast<intptr_t>(p + 4));
    memcpy(p, &r, 4);
    p += 4;
}
// The stub: push rbx; push rsi; sub rsp,28h; mov rbx,rcx; call [tramp] (the routine's first bytes, then on into it);
// mov rsi,rax; lock inc [busy]; mov rax,[cb]; if rax: mov rcx,rbx; call rax; lock dec [busy]; mov rax,rsi; return.
// rdx, r8 and r9 reach the routine untouched (it takes no stack arguments: checked in the executable).
void buildHook(Hook* h, uintptr_t target, size_t patch, uint64_t magic) {
    memset(h, 0, sizeof *h);
    h->magic = magic;
    h->target = target;
    memcpy(h->saved, reinterpret_cast<const void*>(target), patch);
    uint8_t* t = h->trampCode;
    memcpy(t, h->saved, patch);
    t += patch;
    emit(t, {0xFF, 0x25, 0, 0, 0, 0});
    const uint64_t back = target + patch;
    memcpy(t, &back, 8);
    h->tramp = reinterpret_cast<uint64_t>(h->trampCode);
    uint8_t* p = h->stub;
    if (magic == kRecordMagic) {  // its callback gets the second argument too: the same with rdi for it (three pushes, sub rsp,20h)
        emit(p, {0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCB, 0x48, 0x89, 0xD7, 0xFF, 0x15});
        rel32(p, &h->tramp);
        emit(p, {0x48, 0x89, 0xC6, 0xF0, 0xFF, 0x05});
        rel32(p, &h->busy);
        emit(p, {0x48, 0x8B, 0x05});
        rel32(p, &h->cb);
        emit(p, {0x48, 0x85, 0xC0, 0x74, 0x08, 0x48, 0x89, 0xD9, 0x48, 0x89, 0xFA, 0xFF, 0xD0, 0xF0, 0xFF, 0x0D});
        rel32(p, &h->busy);
        emit(p, {0x48, 0x89, 0xF0, 0x48, 0x83, 0xC4, 0x20, 0x5F, 0x5E, 0x5B, 0xC3});
        const uint8_t uw[12] = {0x01, 0x07, 0x04, 0x00, 0x07, 0x32, 0x03, 0x70, 0x02, 0x60, 0x01, 0x30};
        memcpy(h->unwind, uw, sizeof uw);
        const auto at = reinterpret_cast<uintptr_t>(h);
        h->rf.BeginAddress = DWORD(reinterpret_cast<uintptr_t>(h->stub) - at);
        h->rf.EndAddress = DWORD(reinterpret_cast<uintptr_t>(p) - at);
        h->rf.UnwindData = DWORD(reinterpret_cast<uintptr_t>(h->unwind) - at);
        return;
    }
    emit(p, {0x53, 0x56, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCB});
    emit(p, {0xFF, 0x15});
    rel32(p, &h->tramp);
    emit(p, {0x48, 0x89, 0xC6, 0xF0, 0xFF, 0x05});
    rel32(p, &h->busy);
    emit(p, {0x48, 0x8B, 0x05});
    rel32(p, &h->cb);
    emit(p, {0x48, 0x85, 0xC0, 0x74, 0x05, 0x48, 0x89, 0xD9, 0xFF, 0xD0});
    emit(p, {0xF0, 0xFF, 0x0D});
    rel32(p, &h->busy);
    emit(p, {0x48, 0x89, 0xF0, 0x48, 0x83, 0xC4, 0x28, 0x5E, 0x5B, 0xC3});
    // unwind data (push rbx, push rsi, sub rsp 28h), so the system and RtlVirtualUnwind can walk through the stub
    const uint8_t uw[12] = {0x01, 0x06, 0x03, 0x00, 0x06, 0x42, 0x02, 0x60, 0x01, 0x30, 0x00, 0x00};
    memcpy(h->unwind, uw, sizeof uw);
    const auto base = reinterpret_cast<uintptr_t>(h);
    h->rf.BeginAddress = DWORD(reinterpret_cast<uintptr_t>(h->stub) - base);
    h->rf.EndAddress = DWORD(reinterpret_cast<uintptr_t>(p) - base);
    h->rf.UnwindData = DWORD(reinterpret_cast<uintptr_t>(h->unwind) - base);
}
// Writes n bytes over code while every other thread is held, and only if none of them is inside the first `guard`
// bytes. Nothing in the held part allocates or takes a lock. Returns the threads held, or -1/-2/-3.
int patchCode(uintptr_t target, const uint8_t* bytes, size_t n, size_t guard) {
    HANDLE th[1024];
    char held[1024] = {};
    int count = 0;
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{};
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te))
        do {
            if (te.th32OwnerProcessID == pid && te.th32ThreadID != me && count < 1024)
                if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID)) th[count++] = h;
        } while (Thread32Next(snap, &te));
    CloseHandle(snap);
    int result = 0;
    for (int i = 0; i < count; ++i) held[i] = SuspendThread(th[i]) != DWORD(-1);
    for (int i = 0; i < count && result == 0; ++i) {
        if (!held[i]) continue;
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(th[i], &c) && c.Rip >= target && c.Rip < target + guard) result = -2;
    }
    if (result == 0) {
        DWORD old = 0;
        if (VirtualProtect(reinterpret_cast<void*>(target), n, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(reinterpret_cast<void*>(target), bytes, n);
            VirtualProtect(reinterpret_cast<void*>(target), n, old, &old);
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(target), n);
            result = 1;
        } else
            result = -3;
    }
    for (int i = 0; i < count; ++i) {
        if (held[i]) ResumeThread(th[i]);
        CloseHandle(th[i]);
    }
    return result == 1 ? count : result;
}
// A stub put in place by an earlier Kerosene in this game (before an Insert reload): found by its address, kept in
// the process environment.
Hook* findHook(const HookSite& s) {
    char v[40] = {};
    if (!GetEnvironmentVariableA(s.env, v, sizeof v)) return nullptr;
    const auto a = uintptr_t(_strtoui64(v, nullptr, 16));
    Hook probe{};
    if (a < 0x10000 || !readable(a, sizeof(Hook)) || !peek(a, &probe, sizeof probe) || probe.magic != s.magic || probe.target != g_base + s.sig->rva)
        return nullptr;
    return reinterpret_cast<Hook*>(a);
}
// Our jump: jmp [rip+0] to the stub, the rest nops.
void jumpBytes(const Hook* h, uint8_t* out, size_t n) {
    memset(out, 0x90, n);
    out[0] = 0xFF, out[1] = 0x25;
    out[2] = out[3] = out[4] = out[5] = 0;
    const uint64_t to = reinterpret_cast<uint64_t>(h->stub);
    memcpy(out + 6, &to, 8);
}
// "" or why not.
std::string installHook(int which) {
    HookSite& s = g_sites[which];
    if (!s.h) s.h = findHook(s);
    const uintptr_t target = g_base + s.sig->rva;
    if (s.h && s.h->installed) {
        uint8_t want[24], now[24] = {};
        jumpBytes(s.h, want, s.sig->n);
        if (peek(target, now, s.sig->n) && memcmp(now, want, s.sig->n) == 0) return "";
        return std::string("the game's ") + s.what + " routine was changed by something else";
    }
    if (!sigOk(*s.sig)) return std::string("the game's ") + s.what + " routine isn't what 1.0.2.1 has (another mod may hook it)";
    if (!s.h) {
        auto* h = static_cast<Hook*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!h) return "no memory for the stub";
        buildHook(h, target, s.sig->n, s.magic);
        FlushInstructionCache(GetCurrentProcess(), h, 0x1000);
        if (!RtlAddFunctionTable(&h->rf, 1, reinterpret_cast<DWORD64>(h))) util::log("bodyshape: %s stub: unwind data not registered (continuing)", s.what);
        char v[40];
        snprintf(v, sizeof v, "%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(h)));
        SetEnvironmentVariableA(s.env, v);
        s.h = h;
    }
    uint8_t jmp[24];
    jumpBytes(s.h, jmp, s.sig->n);
    int r = -2;
    for (int tries = 0; tries < 20 && r == -2; ++tries) r = patchCode(target, jmp, s.sig->n, s.sig->n);
    if (r < 0) return r == -1 ? "could not list the game's threads" : r == -2 ? "a game thread stayed inside the routine" : "the game's code can't be changed";
    s.h->installed = 1;
    util::log("bodyshape: %s hook in place at %p (stub %p, %d threads held for the write)", s.what, reinterpret_cast<void*>(target), static_cast<void*>(s.h->stub), r);
    return "";
}
void attach(int which, void (*cb)(uintptr_t)) {
    Hook* h = g_sites[which].h;
    if (h && h->installed) InterlockedExchangePointer(&h->cb, g_sites[which].mine = reinterpret_cast<void*>(cb));
}
// Only what is ours: after an Insert reload the next Kerosene may have put its own there before this one is gone.
void detachAll(bool wait) {
    for (HookSite& s : g_sites)
        if (s.h && s.mine) InterlockedCompareExchangePointer(&s.h->cb, nullptr, s.mine);
    if (!wait) return;
    for (HookSite& s : g_sites)
        if (s.h)
            for (int i = 0; i < 2000 && s.h->busy > 0; ++i) Sleep(1);
}

// ---- the skeleton ---------------------------------------------------------------------------
// A skeleton object: +0 the pose buffer (48 bytes per slot: rotation, translation, scale; locals for n slots, then the
// root and the object-space transforms, then the bone -> slot table), +0x1D0 bones of the rig, +0x1D4 all bones,
// +0x1D8 posed slots.
struct Skel {
    uintptr_t obj = 0, buf = 0;
    int n = 0;
    uint32_t count = 0, n0 = 0;
    uintptr_t slotTab() const { return buf + size_t(2 * n + 1) * 48; }
};
uintptr_t guardedGetter(uintptr_t fn, uintptr_t ctx) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uintptr_t)>(fn)(ctx);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool openSkel(uintptr_t ped, Skel& s) {
    s = {};
    uintptr_t vt = 0, fn = 0, parts = 0;
    if (!ped || !rd(ped, vt) || !inImage(vt) || !rd(vt + 0xA8, fn) || !inImage(fn)) return false;
    const uintptr_t obj = guardedGetter(fn, ped);
    int32_t n = 0;
    uint32_t p = 0;
    if (obj < 0x10000 || !rd(obj, s.buf) || !rd(obj + 0x14, p) || !rd(obj + 0x1D0, s.n0) || !rd(obj + 0x1D4, s.count) || !rd(obj + 0x1D8, n)) return false;
    (void)parts;
    if (n <= 0 || n > 2048 || s.count == 0 || s.count > 4096 || p == 0 || p > 48 || s.n0 > s.count) return false;
    s.n = n;
    // Its first and its last bytes: asking Windows about it took 0.45 ms every time, as the game's memory is one piece of gigabytes. All of
    // it is read under SEH anyway.
    uint32_t end = 0;
    if (!rd(s.buf, end) || !rd(s.buf + size_t(2 * n + 1) * 48 + size_t(s.count) * 4 - 4, end)) return false;
    s.obj = obj;
    return true;
}
int boneIndex(uintptr_t skel, uint32_t id) {  // by its name's hash
    int ix = -1;
    __try {
        if (!reinterpret_cast<bool (*)(uintptr_t, uint32_t, int*)>(g_base + kBoneIndex)(skel, id, &ix)) ix = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ix = -1;
    }
    return ix;
}
int boneIndex(uintptr_t skel, const char* name) { return boneIndex(skel, util::joaat(name)); }
int slotOf(const Skel& s, int bone) {
    int16_t slot = -1;
    if (bone < 0 || bone >= int(s.count) || !rd(s.slotTab() + size_t(bone) * 2, slot) || slot < 0 || slot >= s.n) return -1;
    return slot;
}
int parentOf(const Skel& s, int bone) {
    int16_t parent = -1;
    if (bone < 0) return -1;
    if (bone < int(s.n0)) {
        uintptr_t sd = 0, par0 = 0;
        if (rd(s.obj + 0x18, sd) && sd > 0x10000 && rd(sd + 0x40, par0) && par0 > 0x10000) rd(par0 + size_t(bone) * 2, parent);
    } else {
        uintptr_t par1 = 0;
        if (rd(s.obj + 0x198, par1) && par1 > 0x10000) rd(par1 + size_t(bone - s.n0) * 2, parent);
    }
    return parent;
}
struct alignas(16) V4 { float x = 0, y = 0, z = 0, w = 0; };
bool worldPos(uintptr_t skel, int bone, float* o) {
    V4 v;
    if (bone < 0) return false;
    __try {
        reinterpret_cast<void (*)(uintptr_t, V4*, int)>(g_base + kWorldPos)(skel, &v, bone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(v.x + v.y + v.z)) return false;
    o[0] = v.x, o[1] = v.y, o[2] = v.z;
    return true;
}
bool worldRot(uintptr_t skel, int bone, float* q) {
    V4 v;
    if (bone < 0) return false;
    __try {
        reinterpret_cast<void (*)(uintptr_t, V4*, int)>(g_base + kWorldRot)(skel, &v, bone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(v.x + v.y + v.z + v.w)) return false;
    q[0] = v.x, q[1] = v.y, q[2] = v.z, q[3] = v.w;
    return true;
}
inline void qrot(const float* q, const float* v, float* o) {
    const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    const float x = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    const float y = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    const float z = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
    o[0] = x, o[1] = y, o[2] = z;
}
inline void qmul(const float* a, const float* b, float* o) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    o[0] = x, o[1] = y, o[2] = z, o[3] = w;
}
inline float vlen(const float* v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
inline void arc(const float* a, const float* b, float* q) {  // the shortest turn taking direction a to direction b
    const float la = vlen(a), lb = vlen(b);
    q[0] = q[1] = q[2] = 0, q[3] = 1;
    if (la < 1e-5f || lb < 1e-5f) return;
    const float ua[3] = {a[0] / la, a[1] / la, a[2] / la}, ub[3] = {b[0] / lb, b[1] / lb, b[2] / lb};
    const float d = ua[0] * ub[0] + ua[1] * ub[1] + ua[2] * ub[2];
    if (d < -0.999f) return;
    const float c[4] = {ua[1] * ub[2] - ua[2] * ub[1], ua[2] * ub[0] - ua[0] * ub[2], ua[0] * ub[1] - ua[1] * ub[0], 1 + d};
    const float n = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2] + c[3] * c[3]);
    if (n < 1e-6f) return;
    for (int i = 0; i < 4; ++i) q[i] = c[i] / n;
}
using UpdateFn = void (*)(uintptr_t);

// Sets are bound on the UI fiber and read by whichever game thread poses the skeleton. Three of each rotate and a set
// is rebound at most every 100 ms, so a set a pose thread still reads is never the one being filled.
template <class T> struct Ring {
    T sets[3];
    std::atomic<T*> live{nullptr};
    int next = 0;
    double boundAt = -1;
    T* fresh() { T* s = &sets[next]; next = (next + 1) % 3; *s = T{}; return s; }
};

// ---- face shape -----------------------------------------------------------------------------
struct FaceEnt { int slot = -1, bone = -1; float t[3] = {0, 0, 0}, s[3] = {1, 1, 1}, lt[3] = {}, bt[3] = {}, ls[3] = {}, bs[3] = {1, 1, 1}; bool seen = false; };
struct FaceSet { uintptr_t skel = 0; int n = 0, slots = 0; FaceEnt e[40]; };
Ring<FaceSet> g_face;
void facePose(uintptr_t skel) {
    FaceSet* S = g_face.live.load(std::memory_order_acquire);
    if (!S || S->skel != skel) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots) return;
    for (int i = 0; i < S->n; ++i) {
        FaceEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n) continue;
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48);
        if (!e.seen || d[4] != e.lt[0] || d[5] != e.lt[1] || d[6] != e.lt[2]) e.bt[0] = d[4], e.bt[1] = d[5], e.bt[2] = d[6];  // the game's own value
        if (!e.seen || d[8] != e.ls[0] || d[9] != e.ls[1] || d[10] != e.ls[2]) e.bs[0] = d[8], e.bs[1] = d[9], e.bs[2] = d[10];
        const float nt[3] = {e.bt[0] + e.t[0], e.bt[1] + e.t[1], e.bt[2] + e.t[2]};
        const float ns[3] = {e.bs[0] * e.s[0], e.bs[1] * e.s[1], e.bs[2] * e.s[2]};
        if (!std::isfinite(nt[0] + nt[1] + nt[2] + ns[0] + ns[1] + ns[2])) continue;
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        d[8] = ns[0], d[9] = ns[1], d[10] = ns[2];
        memcpy(e.lt, nt, 12), memcpy(e.ls, ns, 12);
        e.seen = true;
    }
    reinterpret_cast<UpdateFn>(g_base + kSkelUpdate)(skel);
}
// (Re)binds the face offsets to the player's skeleton; false when none could be bound.
bool faceBind(uintptr_t ped, const Shape& sh) {
    if (!anyFace(sh)) { g_face.live.store(nullptr, std::memory_order_release); return true; }
    Skel s;
    if (!openSkel(ped, s)) return false;
    auto idx = [&](const char* nm) { return boneIndex(s.obj, nm); };
    float el[3], er[3], hd[3], nk[3];
    if (!worldPos(s.obj, idx("fb_l_eyeball"), el) || !worldPos(s.obj, idx("fb_r_eyeball"), er) || !worldPos(s.obj, idx("skel_head"), hd) ||
        !worldPos(s.obj, idx("skel_neck1"), nk))
        return false;
    auto norm = [](float* v) {
        const float l = vlen(v);
        if (!(l > 1e-6f)) return false;
        v[0] /= l, v[1] /= l, v[2] /= l;
        return true;
    };
    // the head's own directions in the world right now: side (to the left), up, forward
    float side[3] = {el[0] - er[0], el[1] - er[1], el[2] - er[2]}, up[3] = {hd[0] - nk[0], hd[1] - nk[1], hd[2] - nk[2]};
    if (!norm(side)) return false;
    const float du = up[0] * side[0] + up[1] * side[1] + up[2] * side[2];
    for (int i = 0; i < 3; ++i) up[i] -= side[i] * du;
    if (!norm(up)) return false;
    float fwd[3] = {side[1] * up[2] - side[2] * up[1], side[2] * up[0] - side[0] * up[2], side[0] * up[1] - side[1] * up[0]};
    const float em[3] = {(el[0] + er[0]) / 2 - hd[0], (el[1] + er[1]) / 2 - hd[1], (el[2] + er[2]) / 2 - hd[2]};
    if (fwd[0] * em[0] + fwd[1] * em[1] + fwd[2] * em[2] < 0) fwd[0] = -fwd[0], fwd[1] = -fwd[1], fwd[2] = -fwd[2];
    const float* dir[3] = {side, up, fwd};
    FaceSet* live = g_face.live.load();
    FaceSet* S = g_face.fresh();
    S->skel = s.obj, S->slots = s.n;
    auto entry = [&](const char* bone) -> FaceEnt* {
        const int b = idx(bone), slot = slotOf(s, b);
        if (slot < 0) return nullptr;
        for (int i = 0; i < S->n; ++i)
            if (S->e[i].slot == slot) return &S->e[i];
        if (S->n >= 40) return nullptr;
        FaceEnt& e = S->e[S->n++];
        e.slot = slot, e.bone = b;
        if (live && live->skel == S->skel)  // what is known of the game's own values carries over
            for (int i = 0; i < live->n; ++i)
                if (live->e[i].slot == slot && live->e[i].seen) {
                    memcpy(e.lt, live->e[i].lt, 12), memcpy(e.bt, live->e[i].bt, 12), memcpy(e.ls, live->e[i].ls, 12), memcpy(e.bs, live->e[i].bs, 12);
                    e.seen = true;
                }
        return &e;
    };
    for (int c = 0; c < NF; ++c) {
        const float v = std::min(kFace[c].hi, std::max(kFace[c].lo, faceValue(c, sh.face[c])));
        for (int k = 0; k < 2; ++k) {
            if (!kFace[c].bone[k]) continue;
            FaceEnt* e = entry(kFace[c].bone[k]);
            if (!e || v == 0) continue;
            const int kind = kFace[c].kind;
            if (kind == F_ALL) {
                for (float& x : e->s) x *= 1.f + v;
            } else if (kind <= F_FWD) {  // scale along the bone axis closest to the head's side / up / forward
                float q[4];
                if (!worldRot(s.obj, e->bone, q)) continue;
                int best = 0;
                float bd = -1;
                for (int a = 0; a < 3; ++a) {
                    const float ax[3] = {a == 0 ? 1.f : 0.f, a == 1 ? 1.f : 0.f, a == 2 ? 1.f : 0.f};
                    float w[3];
                    qrot(q, ax, w);
                    const float d = std::fabs(w[0] * dir[kind][0] + w[1] * dir[kind][1] + w[2] * dir[kind][2]);
                    if (d > bd) bd = d, best = a;
                }
                e->s[best] *= 1.f + v;
            } else {  // move: the head's direction, turned into the parent bone's space
                float q[4];
                if (!worldRot(s.obj, parentOf(s, e->bone), q)) continue;
                const float* want = dir[kind == F_MBACK ? 2 : kind - F_MSIDE];
                const float sg = (kind == F_MSIDE && k == 1) || kind == F_MBACK ? -1.f : 1.f;
                const float wv[3] = {want[0] * v * sg, want[1] * v * sg, want[2] * v * sg};
                const float qc[4] = {-q[0], -q[1], -q[2], q[3]};
                float lv[3];
                qrot(qc, wv, lv);
                if (!std::isfinite(lv[0] + lv[1] + lv[2])) continue;
                for (int i = 0; i < 3; ++i) e->t[i] += lv[i];
            }
        }
    }
    g_face.live.store(S, std::memory_order_release);
    return true;
}

// ---- bounce -----------------------------------------------------------------------------------
struct BounceEnt { int slot = -1, pslot = -1, grp = 0, side = 0; float bt[3] = {}, lt[3] = {}, x[3] = {}, v[3] = {}; bool seen = false, init = false; };
struct BounceSet { uintptr_t skel = 0; int n = 0, slots = 0; float amt[2] = {}, k = 0, c = 0; int64_t last = 0; BounceEnt e[4]; };
Ring<BounceSet> g_bounce;
constexpr float kBounceMax = 0.05f;  // metres a bone may leave its place
// This pass's swing per spring (left / right breast, left / right butt), in object space: the clothes over them get the
// same push. Written by the bounce and read by the fit in the same pass, on the thread posing the player's skeleton.
// (Plain globals, not thread_local: larp redirects the game's thread-local storage.)
float g_swing[4][3];
std::atomic<uintptr_t> g_swingSkel{0};
void bouncePose(uintptr_t skel) {
    BounceSet* S = g_bounce.live.load(std::memory_order_acquire);
    if (g_swingSkel.load(std::memory_order_relaxed) == skel) g_swingSkel.store(0, std::memory_order_relaxed);
    if (!S || S->skel != skel) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots) return;
    static double qpf = 0;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (qpf == 0) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        qpf = double(f.QuadPart);
    }
    double dt = S->last ? double(now.QuadPart - S->last) / qpf : 0;
    const bool fresh = dt <= 0 || dt > 0.25;    // first pass, or the game stood still (pause, loading): from rest
    const bool again = !fresh && dt < 0.002;    // a second pass in the same frame: no time passes
    if (!again) S->last = now.QuadPart;
    dt = again ? 0 : std::min(dt, 1.0 / 30);
    const auto upd = reinterpret_cast<UpdateFn>(g_base + kSkelUpdate);
    upd(skel);  // this pose's object-space transforms (the parents' places are read from them)
    bool wrote = false;
    memset(g_swing, 0, sizeof g_swing);
    for (int i = 0; i < S->n; ++i) {
        BounceEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n || e.pslot < 0 || e.pslot >= n) continue;
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48);
        const float* P = reinterpret_cast<const float*>(buf + size_t(n + 1 + e.pslot) * 48);
        if (!e.seen || d[4] != e.lt[0] || d[5] != e.lt[1] || d[6] != e.lt[2]) e.bt[0] = d[4], e.bt[1] = d[5], e.bt[2] = d[6];
        const float sv[3] = {e.bt[0] * P[8], e.bt[1] * P[9], e.bt[2] * P[10]};
        float r[3];
        qrot(P, sv, r);
        const float pt[3] = {P[4] + r[0], P[5] + r[1], P[6] + r[2]};  // where the animation puts it
        if (!std::isfinite(pt[0] + pt[1] + pt[2])) continue;
        const float dx = e.x[0] - pt[0], dy = e.x[1] - pt[1], dz = e.x[2] - pt[2];
        if (fresh || !e.init || dx * dx + dy * dy + dz * dz > 0.09f) {
            memcpy(e.x, pt, 12);
            e.v[0] = e.v[1] = e.v[2] = 0;
            e.init = true;
        }
        const int steps = again ? 0 : std::max(1, int(std::ceil(dt * 240.0)));
        const float h = steps ? float(dt / steps) : 0.f;
        for (int st = 0; st < steps; ++st)
            for (int a = 0; a < 3; ++a) {
                e.v[a] += (-S->k * (e.x[a] - pt[a]) - S->c * e.v[a]) * h;
                e.x[a] += e.v[a] * h;
            }
        float off[3] = {(e.x[0] - pt[0]) * S->amt[e.grp], (e.x[1] - pt[1]) * S->amt[e.grp], (e.x[2] - pt[2]) * S->amt[e.grp]};
        float len = vlen(off);
        if (!std::isfinite(len)) { e.init = false; continue; }
        if (len > kBounceMax) for (float& o : off) o *= kBounceMax / len;
        memcpy(g_swing[(e.grp * 2 + e.side) & 3], off, 12);
        const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
        float lo[3];
        qrot(qc, off, lo);
        for (int a = 0; a < 3; ++a) lo[a] = std::fabs(P[8 + a]) > 1e-3f ? lo[a] / P[8 + a] : 0.f;
        const float nt[3] = {e.bt[0] + lo[0], e.bt[1] + lo[1], e.bt[2] + lo[2]};
        if (!std::isfinite(nt[0] + nt[1] + nt[2])) continue;
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = true;
        wrote = true;
    }
    g_swingSkel.store(skel, std::memory_order_relaxed);
    if (wrote) upd(skel);
}
bool bounceBind(uintptr_t ped, const Shape& sh) {
    if (!anyBounce(sh)) { g_bounce.live.store(nullptr, std::memory_order_release); return true; }
    Skel s;
    if (!openSkel(ped, s)) return false;
    BounceSet* live = g_bounce.live.load();
    BounceSet* S = g_bounce.fresh();
    S->skel = s.obj, S->slots = s.n;
    S->amt[0] = std::min(2.f, std::max(0.f, sh.bounce[0] / 100.f)), S->amt[1] = std::min(2.f, std::max(0.f, sh.bounce[1] / 100.f));
    const float hz = 6.0f - 3.5f * std::min(1.f, std::max(0.f, sh.bounce[2] / 100.f));      // softer: slower
    const float zeta = 0.45f - 0.37f * std::min(1.f, std::max(0.f, sh.bounce[3] / 100.f));  // settling: swings on
    const float w = 6.2831853f * hz;
    S->k = w * w, S->c = 2.f * zeta * w;
    for (int g = 0; g < 2; ++g)
        for (int k = 0; k < 2 && S->amt[g] > 0; ++k) {
            const int b = boneIndex(s.obj, kBounceBone[g][k]);
            const int sl = slotOf(s, b), ps = b >= 0 ? slotOf(s, parentOf(s, b)) : -1;
            if (sl < 0 || ps < 0) continue;
            BounceEnt& e = S->e[S->n++];
            e.slot = sl, e.pslot = ps, e.grp = g, e.side = k;
            if (live && live->skel == S->skel)  // the swing carries over
                for (int i = 0; i < live->n; ++i)
                    if (live->e[i].slot == sl) e = live->e[i], e.grp = g, e.side = k, e.pslot = ps;
        }
    g_bounce.live.store(S, std::memory_order_release);
    return true;
}

// ---- clothes fit ------------------------------------------------------------------------------
struct FitEnt { int slot = -1, grp = 0, pslot = -1, follow = -1; float fw = 0, bt[3] = {}, lt[3] = {}; bool seen = false; };
struct FitSet { uintptr_t skel = 0; int n = 0, slots = 0; float off[NFIT] = {}; FitEnt e[NFB]; };
Ring<FitSet> g_fit;
// Which bounce spring a garment bone lies over (0/1 breasts, 2/3 butt; -1 none), and how much of its swing it takes.
int followOf(const char* name, float& w) {
    const std::string s = name;
    auto has = [&](const char* k) { return s.find(k) != std::string::npos; };
    w = 1.f;
    if (has("gm_bra_l_")) return 0;
    if (has("gm_bra_r_")) return 1;
    if (has("thighbutt")) return has("_l_thighbutt") ? 2 : 3;
    w = 0.6f;
    if (has("spine4_lf") || has("spine5_lf")) return 0;
    if (has("spine4_rf") || has("spine5_rf")) return 1;
    if (has("pelvis_lb") || has("gm_u01_l_thigh01_cb") || has("gm_l01_l_thigh01_cb")) return 2;
    if (has("pelvis_rb") || has("gm_u01_r_thigh01_cb") || has("gm_l01_r_thigh01_cb")) return 3;
    return -1;
}
void fitPose(uintptr_t skel) {
    FitSet* S = g_fit.live.load(std::memory_order_acquire);
    if (!S || S->skel != skel) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots) return;
    const bool swing = g_swingSkel.load(std::memory_order_relaxed) == skel;  // g_swing is of this pass
    bool wrote = false;
    for (int i = 0; i < S->n; ++i) {
        FitEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n) continue;
        float jl[3] = {0, 0, 0};  // the swing of the body under this bone, in its parent's space
        if (swing && e.follow >= 0 && e.pslot >= 0 && e.pslot < n) {
            const float* P = reinterpret_cast<const float*>(buf + size_t(n + 1 + e.pslot) * 48);
            const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
            const float wo[3] = {g_swing[e.follow][0] * e.fw, g_swing[e.follow][1] * e.fw, g_swing[e.follow][2] * e.fw};
            qrot(qc, wo, jl);
            for (int a = 0; a < 3; ++a) jl[a] = std::fabs(P[8 + a]) > 1e-3f ? jl[a] / P[8 + a] : 0.f;
            if (!std::isfinite(jl[0] + jl[1] + jl[2])) jl[0] = jl[1] = jl[2] = 0;
        }
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48);
        if (!e.seen || d[4] != e.lt[0] || d[5] != e.lt[1] || d[6] != e.lt[2]) e.bt[0] = d[4], e.bt[1] = d[5], e.bt[2] = d[6];
        if (e.grp >= kFitAxial) {  // longer along its own line; the arm length is shared by upper arm and forearm
            const float al = vlen(e.bt);
            const float ao = std::max(0.f, S->off[e.grp]) * (e.grp == 7 ? 0.5f : 1.f);
            if (!std::isfinite(al) || al < 0.01f) continue;
            const float k = 1.f + ao / al;
            const float at[3] = {e.bt[0] * k, e.bt[1] * k, e.bt[2] * k};
            d[4] = at[0], d[5] = at[1], d[6] = at[2];
            memcpy(e.lt, at, 12);
            e.seen = wrote = true;
            continue;
        }
        // outward: away from the body bone's own line (its x axis runs along the bone)
        const float len = std::sqrt(e.bt[1] * e.bt[1] + e.bt[2] * e.bt[2]);
        if (!std::isfinite(len)) continue;
        float o = len < 0.01f ? 0.f : S->off[e.grp];
        if (o < -len * 0.8f) o = -len * 0.8f;  // never through the bone
        const float ul = len < 0.01f ? 1.f : len;
        const float nt[3] = {e.bt[0] + jl[0], e.bt[1] + e.bt[1] / ul * o + jl[1], e.bt[2] + e.bt[2] / ul * o + jl[2]};
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = wrote = true;
    }
    if (wrote) reinterpret_cast<UpdateFn>(g_base + kSkelUpdate)(skel);
}
bool fitBind(uintptr_t ped, const Shape& sh) {
    if (!anyFit(sh) && !anyBounce(sh)) { g_fit.live.store(nullptr, std::memory_order_release); return true; }
    Skel s;
    if (!openSkel(ped, s)) return false;
    FitSet* live = g_fit.live.load();
    FitSet* S = g_fit.fresh();
    S->skel = s.obj, S->slots = s.n;
    for (int c = 0; c < NFIT; ++c) S->off[c] = std::min(kFitHi, std::max(kFit[c].lo, sh.fit[c])) * 0.01f;
    for (const FitBone& b : kFitBones) {
        float fw = 0;
        int follow = followOf(b.name, fw);
        if (follow >= 0 && sh.bounce[follow / 2] <= 0) follow = -1;
        if (S->off[b.grp] == 0 && follow < 0) continue;
        const int bi = boneIndex(s.obj, b.name), slot = slotOf(s, bi);
        if (slot < 0) continue;
        int pslot = -1;
        if (follow >= 0 && (pslot = slotOf(s, parentOf(s, bi))) < 0) follow = -1;
        if (S->off[b.grp] == 0 && follow < 0) continue;
        FitEnt& e = S->e[S->n++];
        if (live && live->skel == S->skel)
            for (int i = 0; i < live->n; ++i)
                if (live->e[i].slot == slot) e = live->e[i];
        e.slot = slot, e.grp = b.grp, e.pslot = pslot, e.follow = follow, e.fw = fw;
    }
    g_fit.live.store(S, std::memory_order_release);
    return true;
}

// ---- standing height ----------------------------------------------------------------------------
// The game holds the hips at the rig's own height whatever size the body has, so a bigger body stands on bent knees.
// The root is lifted by the share its legs are longer by, the legs are straightened so the feet stay where they were,
// and the lift goes into the frame the skeleton was posed from and its copies (hair, lashes and cloth are worked out
// from those).
std::atomic<uintptr_t> g_hlSkel{0};
std::atomic<int> g_hlSlot{-1};
std::atomic<float> g_hlOff{0};       // share of the hip height to lift by; 0 = off
int g_hlLeg[2][3] = {{-1, -1, -1}, {-1, -1, -1}};  // thigh, calf, foot slots (written before g_hlSkel)
float g_hlLast[3] = {};
bool g_hlSeen = false;
std::atomic<uintptr_t> g_hlOwner{0}, g_hlMap{0};
std::atomic<float> g_hlNow{0};       // the lift of the last pass (metres)
uintptr_t g_hlWork[32] = {};         // working frames: the ones the skeleton was posed from
std::atomic<int> g_hlWorkN{0};
std::atomic<uintptr_t> g_hlState{0};
constexpr float kHlRate = 0.003f;    // metres the lift may change per pass
struct HlFr { uintptr_t f; float z, lift; };
HlFr g_hlFr[16] = {};
int g_hlFrNext = 0;
std::atomic_flag g_hlLock = ATOMIC_FLAG_INIT;
struct HlLock {
    HlLock() { while (g_hlLock.test_and_set(std::memory_order_acquire)) _mm_pause(); }
    ~HlLock() { g_hlLock.clear(std::memory_order_release); }
};
inline bool hlIsWork(uintptr_t f) {
    const int n = std::min(g_hlWorkN.load(std::memory_order_acquire), 32);
    for (int i = 0; i < n; ++i)
        if (g_hlWork[i] == f) return true;
    return false;
}
inline void hlNoteWork(uintptr_t f) {
    if (hlIsWork(f)) return;
    const int n = g_hlWorkN.load(std::memory_order_relaxed);
    if (n < 32) {
        g_hlWork[n] = f;
        g_hlWorkN.store(n + 1, std::memory_order_release);
    }
}
inline float hlFrGet(uintptr_t f, float z) {  // lock held: the lift a frame holds (0: none, or its height isn't ours)
    for (const HlFr& e : g_hlFr)
        if (e.f == f) return memcmp(&e.z, &z, 4) == 0 ? e.lift : 0.f;
    return 0;
}
inline void hlFrSet(uintptr_t f, float z, float lift) {
    for (HlFr& e : g_hlFr)
        if (e.f == f) { e.z = z, e.lift = lift; return; }
    g_hlFr[g_hlFrNext] = {f, z, lift};
    g_hlFrNext = (g_hlFrNext + 1) % 16;
}
inline float* hlFrameZ(uintptr_t frame, uintptr_t map, size_t lim) {  // the root's height in a frame, or null
    if (frame < 0x10000 || map < 0x10000 || (frame & 3)) return nullptr;
    const uint16_t ix = *reinterpret_cast<const uint16_t*>(map);
    if (ix == 0xFFFF || (lim && size_t(ix & 0x7FFF) * 4 + 12 > lim)) return nullptr;
    return reinterpret_cast<float*>(frame + size_t(ix & 0x7FFF) * 4) + 2;
}
// The frame this skeleton was posed from: the pose job holds it in rsi and the bone -> frame map in rdi across the call
// at 0x048AB43B; they're read back by unwinding out of the stub. Nothing unless the caller is exactly that call.
bool hlJobFrame(uintptr_t skel, uintptr_t& frame, uintptr_t& map) {
    const Hook* h = g_sites[H_POSE].h;
    if (!h) return false;
    const uintptr_t ret = g_base + kPoseJobRet;
    const uintptr_t s0 = reinterpret_cast<uintptr_t>(h->stub), s1 = s0 + sizeof h->stub;
    CONTEXT c;
    RtlCaptureContext(&c);
    for (int i = 0; i < 10; ++i) {
        const bool inStub = c.Rip >= s0 && c.Rip < s1;
        DWORD64 base = 0;
        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (!rf) return false;
        void* hd = nullptr;
        DWORD64 ef = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, rf, &c, &hd, &ef, nullptr);
        if (inStub) {
            if (c.Rip != ret || c.Rbx != skel) return false;
            frame = uintptr_t(c.Rsi);
            map = uintptr_t(c.Rdi);
            return frame > 0x10000 && map > 0x10000 && (frame & 15) == 0;
        }
    }
    return false;
}
// After the game's pose job: which character's jobs are the player's.
void hlPoseJob(uintptr_t job) {
    if (g_hlOff.load(std::memory_order_relaxed) == 0) return;
    const uintptr_t skel = *reinterpret_cast<const uintptr_t*>(job + 0x30);
    if (!skel || skel != g_hlSkel.load(std::memory_order_acquire)) return;
    g_hlMap.store(*reinterpret_cast<const uintptr_t*>(job + 0x38), std::memory_order_relaxed);
    g_hlOwner.store(*reinterpret_cast<const uintptr_t*>(job + 0x40), std::memory_order_relaxed);
}
// After one of the game's frame copies: a copy of the player's frame carries the lift (the input the movement works
// from never does: lifting that sank the body into the ground).
void hlCopyJob(uintptr_t job) {
    if (g_hlOff.load(std::memory_order_relaxed) == 0) return;
    const uintptr_t owner = *reinterpret_cast<const uintptr_t*>(job + 0x58);
    if (owner < 0x10000 || owner != g_hlOwner.load(std::memory_order_relaxed)) return;
    if (!*reinterpret_cast<const uint8_t*>(job + 0x40)) return;  // another layout: not a plain copy
    const uintptr_t to = *reinterpret_cast<const uintptr_t*>(job + 0x28), from = *reinterpret_cast<const uintptr_t*>(job + 0x30);
    const uintptr_t map = g_hlMap.load(std::memory_order_relaxed);
    const size_t lim = *reinterpret_cast<const uint32_t*>(job + 0x50);
    float* zt = hlFrameZ(to, map, lim);
    const float* zf = hlFrameZ(from, map, lim);
    if (!zt || !zf || lim < 16) return;
    const float lift = g_hlNow.load(std::memory_order_relaxed);
    const float vt = *zt, vf = *zf;
    int role = 1;  // 1 output, 2 stored state, 3 input
    if (hlIsWork(to)) {
        role = 3;
        g_hlState.store(from, std::memory_order_relaxed);
    } else if (to == g_hlState.load(std::memory_order_relaxed))
        role = 2;
    if (role == 3) {  // the input never carries a lift: when the stored state still holds ours, it comes out
        float had = 0;
        if (memcmp(&vt, &vf, 4) == 0) {
            HlLock lk;
            had = hlFrGet(from, vf);
        }
        if (had > 0) *zt = vt - had;
        return;
    }
    if (!hlIsWork(from)) return;
    HlLock lk;
    const float had = memcmp(&vt, &vf, 4) == 0 ? hlFrGet(from, vf) : 0.f;
    if (had > 0)
        hlFrSet(to, vt, had);  // a copy of a frame that is lifted already
    else if (lift >= 0.002f && lift <= 0.5f && std::isfinite(vt)) {
        *zt = vt + lift;
        hlFrSet(to, vt + lift, lift);
    } else
        hlFrSet(to, vt, 0);
}
void hipPose(uintptr_t skel) {
    const float off = g_hlOff.load(std::memory_order_relaxed);
    const int slot = g_hlSlot.load(std::memory_order_relaxed);
    if (off == 0 || slot < 0 || skel != g_hlSkel.load(std::memory_order_acquire)) return;
    float liftOut = 0;
    struct Out { float& v; ~Out() { g_hlNow.store(v, std::memory_order_relaxed); } } out{liftOut};  // the copies of the next pass get this pass's lift
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || slot >= n) return;
    for (auto& lg : g_hlLeg)
        for (int sl : lg)
            if (sl < 0 || sl >= n) return;
    const auto L = [&](int sl) { return reinterpret_cast<float*>(buf + size_t(sl) * 48); };
    const auto G = [&](int sl) { return reinterpret_cast<float*>(buf + size_t(n + 1 + sl) * 48); };
    const auto upd = reinterpret_cast<UpdateFn>(g_base + kSkelUpdate);
    float* d = L(slot);
    uintptr_t frame = 0, fmap = 0;
    float* fz = nullptr;
    float pre = 0;
    if (hlJobFrame(skel, frame, fmap)) fz = hlFrameZ(frame, fmap, 0);
    if (fz) {
        hlNoteWork(frame);
        const float v = *fz;
        {
            HlLock lk;
            pre = hlFrGet(frame, v);
        }
        if (!(pre > 0 && std::fabs(d[6] - v) < 1e-4f)) pre = 0;
    } else if (g_hlSeen && d[4] == g_hlLast[0] && d[5] == g_hlLast[1] && d[6] == g_hlLast[2]) {
        liftOut = g_hlNow.load(std::memory_order_relaxed);
        return;  // still our own pose: the game hasn't written a new one
    }
    if (pre > 0) {  // posed from a frame we lifted already: out first
        d[6] -= pre;
        upd(skel);
    }
    const float base[3] = {d[4], d[5], d[6]};
    // before: where the feet are (they stay there), and how high the hips stand over the lower foot
    float F[2][3], Qf[2][4], T0[2][3];
    for (int k = 0; k < 2; ++k) {
        memcpy(F[k], G(g_hlLeg[k][2]) + 4, 12);
        memcpy(Qf[k], G(g_hlLeg[k][2]), 16);
        memcpy(T0[k], G(g_hlLeg[k][0]) + 4, 12);
    }
    const float hip = std::min(T0[0][2], T0[1][2]) - std::min(F[0][2], F[1][2]);
    // only a body standing on its legs is lifted (seated, in a car, lying or swimming the hips are where they belong),
    // and never further than both legs reach
    float cap = 1e9f, legs = 0;
    for (int k = 0; k < 2; ++k) {
        const float* K = G(g_hlLeg[k][1]) + 4;
        const float a[3] = {K[0] - T0[k][0], K[1] - T0[k][1], K[2] - T0[k][2]}, b[3] = {F[k][0] - K[0], F[k][1] - K[1], F[k][2] - K[2]};
        const float reach = (vlen(a) + vlen(b)) * 0.995f;
        const float dx = F[k][0] - T0[k][0], dy = F[k][1] - T0[k][1], dz = T0[k][2] - F[k][2];
        const float room = reach * reach - dx * dx - dy * dy;
        cap = std::min(cap, room > 0 ? std::sqrt(room) - dz : 0.f);
        legs = std::max(legs, reach);
    }
    if (!(legs > 0.05f)) return;
    const float up = std::min(1.f, std::max(0.f, (hip * (1.f + off) / legs - 0.62f) / 0.14f));  // 0 seated .. 1 standing
    float lift = std::min(off * hip * up * up * (3 - 2 * up), cap);
    const float prev = g_hlNow.load(std::memory_order_relaxed);
    if (std::isfinite(lift)) lift = prev + std::min(kHlRate, std::max(-kHlRate, lift - prev));  // no judder within a stride
    if (!std::isfinite(lift) || lift < 0.002f || lift > 0.5f) {
        g_hlSeen = false;
        return;
    }
    d[6] = base[2] + lift;
    if (fz && std::fabs(*fz - (base[2] + pre)) < 1e-4f) {
        *fz = d[6];
        HlLock lk;
        hlFrSet(frame, d[6], lift);
    }
    liftOut = lift;
    g_hlLast[0] = d[4], g_hlLast[1] = d[5], g_hlLast[2] = d[6];
    g_hlSeen = true;
    upd(skel);
    // the legs: two-bone reach back to where each foot was
    for (int k = 0; k < 2; ++k) {
        const int st = g_hlLeg[k][0], sc = g_hlLeg[k][1], sf = g_hlLeg[k][2];
        float T[3], K[3], E[3], Qt[4], Qc[4];
        memcpy(T, G(st) + 4, 12), memcpy(K, G(sc) + 4, 12), memcpy(E, G(sf) + 4, 12);
        memcpy(Qt, G(st), 16), memcpy(Qc, G(sc), 16);
        const float a[3] = {K[0] - T[0], K[1] - T[1], K[2] - T[2]}, b[3] = {E[0] - K[0], E[1] - K[1], E[2] - K[2]};
        const float tf[3] = {F[k][0] - T[0], F[k][1] - T[1], F[k][2] - T[2]};
        const float l1 = vlen(a), l2 = vlen(b);
        float dist = vlen(tf);
        if (l1 < 1e-3f || l2 < 1e-3f || dist < 1e-3f) continue;
        const float reach = (l1 + l2) * 0.998f;
        const float dir[3] = {tf[0] / dist, tf[1] / dist, tf[2] / dist};
        if (dist > reach) dist = reach;
        const float ad = a[0] * dir[0] + a[1] * dir[1] + a[2] * dir[2];
        float pole[3] = {a[0] - dir[0] * ad, a[1] - dir[1] * ad, a[2] - dir[2] * ad};  // the knee stays on its side
        float pl = vlen(pole);
        if (pl < 1e-4f) {
            const float bd = b[0] * dir[0] + b[1] * dir[1] + b[2] * dir[2];
            pole[0] = -(b[0] - dir[0] * bd), pole[1] = -(b[1] - dir[1] * bd), pole[2] = -(b[2] - dir[2] * bd);
            pl = vlen(pole);
            if (pl < 1e-5f) continue;
        }
        const float x = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist);
        const float y = std::sqrt(std::max(0.f, l1 * l1 - x * x));
        const float nk[3] = {dir[0] * x + pole[0] / pl * y, dir[1] * x + pole[1] / pl * y, dir[2] * x + pole[2] / pl * y};
        const float nf[3] = {dir[0] * dist - nk[0], dir[1] * dist - nk[1], dir[2] * dist - nk[2]};
        float r1[4], r2[4], b1[3], nQt[4], nQc[4], t[4];
        arc(a, nk, r1);
        qrot(r1, b, b1);
        arc(b1, nf, r2);
        qmul(r1, Qt, nQt);
        qmul(r1, Qc, t);
        qmul(r2, t, nQc);
        float* lt = L(st);
        float* lc = L(sc);
        float* lf = L(sf);
        float qp[4], inv[4], o[4];
        const float ltc[4] = {-lt[0], -lt[1], -lt[2], lt[3]};
        qmul(Qt, ltc, qp);  // the thigh's parent, in object space
        inv[0] = -qp[0], inv[1] = -qp[1], inv[2] = -qp[2], inv[3] = qp[3];
        qmul(inv, nQt, o);
        if (!std::isfinite(o[0] + o[1] + o[2] + o[3])) continue;
        float oc[4], of[4];
        inv[0] = -nQt[0], inv[1] = -nQt[1], inv[2] = -nQt[2], inv[3] = nQt[3];
        qmul(inv, nQc, oc);
        inv[0] = -nQc[0], inv[1] = -nQc[1], inv[2] = -nQc[2], inv[3] = nQc[3];
        qmul(inv, Qf[k], of);
        if (!std::isfinite(oc[0] + oc[1] + oc[2] + oc[3] + of[0] + of[1] + of[2] + of[3])) continue;
        memcpy(lt, o, 16), memcpy(lc, oc, 16), memcpy(lf, of, 16);
    }
    upd(skel);
}
// "" or why not.
std::string hipBind(uintptr_t ped, float off) {
    if (off == 0) {
        g_hlOff.store(0);
        return "";
    }
    Skel s;
    if (!openSkel(ped, s)) return "no skeleton";
    const int slot = slotOf(s, boneIndex(s.obj, "skel_root"));
    const char* names[2][3] = {{"skel_l_thigh", "skel_l_calf", "skel_l_foot"}, {"skel_r_thigh", "skel_r_calf", "skel_r_foot"}};
    int leg[2][3];
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 3; ++j)
            if ((leg[k][j] = slotOf(s, boneIndex(s.obj, names[k][j]))) < 0) return std::string("no bone ") + names[k][j];
    if (slot < 0) return "no root bone";
    if (g_hlSkel.load() != s.obj || g_hlSlot.load() != slot) {
        g_hlOff.store(0);
        g_hlSkel.store(0);
        g_hlOwner.store(0);
        g_hlState.store(0);
        g_hlWorkN.store(0);
        g_hlSeen = false;
        memcpy(g_hlLeg, leg, sizeof leg);
        g_hlSlot.store(slot);
        g_hlSkel.store(s.obj, std::memory_order_release);
    }
    g_hlOff.store(std::min(0.45f, std::max(0.f, off)));
    return "";
}

// ---- the callbacks the stubs call --------------------------------------------------------------
std::atomic<int> g_poseFault{0};  // 1: a fault inside the pose callback switched the pose features off
void poseCallback(uintptr_t skel) {
    __try {
        hipPose(skel);
        facePose(skel);
        bouncePose(skel);
        fitPose(skel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_face.live.store(nullptr);
        g_bounce.live.store(nullptr);
        g_fit.live.store(nullptr);
        g_hlOff.store(0);
        g_poseFault.store(1);
    }
}
void copyJobCallback(uintptr_t job) {
    __try {
        hlCopyJob(job);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_hlOff.store(0);
        g_poseFault.store(1);
    }
}
void poseJobCallback(uintptr_t job) {
    __try {
        hlPoseJob(job);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_hlOff.store(0);
        g_poseFault.store(1);
    }
}
#endif  // _WIN32 && _MSC_VER

// ============================================================================================
//  Applying: UI fiber, every frame
// ============================================================================================
uintptr_t g_ped = 0;            // the ped the values were last written to
int g_pedWho = -1;
std::map<uint32_t, float> g_written;  // body controls we wrote, and what
std::map<uint32_t, std::pair<int, double>> g_fights;
std::set<uint32_t> g_letGo;
bool g_sizeWritten = false;
bool g_poseOk = false;          // the pose hook is in place and the callbacks attached
int g_poseTries = 0;
double g_poseRetryAt = 0;
bool g_hipJobs = false;         // the two job hooks for standing height
double g_nextBind = 0;
uintptr_t g_boundSkel = 0;
int g_boundSlots = 0;
bool g_said = false;
bool g_baseRead = false;        // this character's own body was read on this ped

// The values each control should have for this character: base + the slider (more / less), clamped.
void wanted(const Shape& sh, const std::vector<std::pair<uint32_t, bool>>& present, std::map<uint32_t, float>& out) {
    out.clear();
    auto has = [&](uint32_t id) {
        for (auto& p : present) if (p.first == id) return true;
        return false;
    };
    auto baseOf = [&](uint32_t id) { auto it = sh.base.find(id); return it != sh.base.end() ? it->second : 0.f; };
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        if (!has(c.more) || sh.body[i] == 0) continue;
        const float s = sh.body[i] / 100.f;
        const bool pair = c.less && has(c.less);
        out[c.more] = std::min(kCtlMax, std::max(kCtlMin, baseOf(c.more) + (pair ? std::max(s, 0.f) : s)));
        if (pair) out[c.less] = std::min(kCtlMax, std::max(kCtlMin, baseOf(c.less) + std::max(-s, 0.f)));
    }
}

#if defined(_WIN32) && defined(_MSC_VER)
std::vector<Dof> g_dofs;
uint64_t pedObject() { return metaped::pedObject(game::me()); }

// The character played now (JASON, LUCIA), or -1 for anyone else (a model from Peds, no ped).
// Which story character a ped is. VI_GET_PERSCHAR_CHARACTER_HASH answers 0 for the live ped in most of the game (it
// wants the persistent record), so, as game.cpp does, Jason's and Lucia's records are also asked which ped is theirs.
int whoOf(const Ped& p) {
    const uint32_t ch = uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(p));
    if (ch == kJasonHash) return JASON;
    if (ch == kLuciaHash) return LUCIA;
    for (int w : {JASON, LUCIA}) {
        const Entity pc = PERSCHAR::_CREATE_PERSISTENT_CHARACTER(w == JASON ? kJasonHash : kLuciaHash);
        if (pc.valid() && PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc) == p) return w;
    }
    return -1;
}
// The answer is kept for the same ped (a switch between Jason and Lucia is another ped) and asked again every 2 s.
Ped g_whoPed;
int g_whoCached = -1;
uint64_t g_whoAt = 0;
int playedWho() {
    if (game::transformed()) return -1;
    const Ped me = game::me();
    if (!game::exists(me)) return -1;
    const uint64_t t = GetTickCount64();
    if (me == g_whoPed && t - g_whoAt < 2000) return g_whoCached;
    const int who = whoOf(me);
    if (who != g_whoCached || me != g_whoPed)
        util::log("bodyshape: the ped played is %s", who == JASON ? "Jason" : who == LUCIA ? "Lucia" : "not Jason or Lucia");
    g_whoPed = me, g_whoCached = who, g_whoAt = t;
    return who;
}

bool ours(uint32_t id) {
    for (const Control& c : kControls)
        if (c.more == id || (c.less && c.less == id)) return true;
    return false;
}
void readBase(uintptr_t store, Shape& sh, int who) {
    dofsOf(store, g_dofs);
    int added = 0;
    for (const Dof& d : g_dofs)
        if (d.has && ours(d.id) && !sh.base.count(d.id)) {
            sh.base[d.id] = std::min(kCtlMax, std::max(kCtlMin, d.value));
            ++added;
        }
    if (added) {
        util::log("bodyshape: %s's own body read: %d control values kept as the base", whoName(who), added);
        touch();
    }
}

// Every frame while there's something to hold: the body controls, put back when the game resets them.
void applyBody(uintptr_t ped, const Shape& sh, double now) {
    const uintptr_t store = storeOf(ped);
    if (!store) return;
    dofsOf(store, g_dofs);
    std::vector<std::pair<uint32_t, bool>> present;
    present.reserve(g_dofs.size());
    for (const Dof& d : g_dofs) present.emplace_back(d.id, d.has);
    std::map<uint32_t, float> want;
    wanted(sh, present, want);
    // a control we wrote that is back at its start: the character's own value goes back once, then it's the game's
    for (auto it = g_written.begin(); it != g_written.end();) {
        if (want.count(it->first)) { ++it; continue; }
        auto b = sh.base.find(it->first);
        if (b != sh.base.end()) guardedSet(store, it->first, b->second);
        it = g_written.erase(it);
    }
    for (const auto& w : want) {
        if (g_letGo.count(w.first)) continue;
        const Dof* d = nullptr;
        for (const Dof& x : g_dofs) if (x.id == w.first) { d = &x; break; }
        if (!d) continue;
        if (d->has && std::fabs(d->value - w.second) <= 1e-4f) continue;
        // a control the game sets back again and again is one its animation drives: holding it makes the body twitch
        auto& f = g_fights[w.first];
        if (now - f.second > 3.0) f = {0, now};
        if (++f.first > 45) {
            g_letGo.insert(w.first);
            util::log("bodyshape: the game keeps setting control %08X back (%d times in %.1f s): left to the game", w.first, f.first, now - f.second);
            continue;
        }
        if (guardedSet(store, w.first, w.second)) g_written[w.first] = w.second;
    }
}

// The pose features (face, bounce, fit, standing): bound again when a value changed, and once a second if the
// skeleton changed (a load, a model change, other clothes).
void applyPose(uintptr_t ped, const Shape& sh, double now, bool changed) {
    const float own = sh.own > 0 ? sh.own : 1.f;
    const float onPed = sizeNow(ped);
    const float hipShare = sh.stand && onPed > 0 ? std::max(0.f, onPed / own - 1.f) : 0.f;
    const bool need = anyFace(sh) || anyBounce(sh) || anyFit(sh) || hipShare >= 0.01f;
    if (!need) {
        if (g_face.live.load() || g_bounce.live.load() || g_fit.live.load() || g_hlOff.load() != 0) {
            g_face.live.store(nullptr);
            g_bounce.live.store(nullptr);
            g_fit.live.store(nullptr);
            g_hlOff.store(0);
        }
        return;
    }
    if (!g_poseWhy.empty() || g_poseFault.load()) return;
    if (!g_poseOk) {
        // a game thread can be inside the routine's first bytes at that moment: tried again a few times, 5 s apart
        if (now < g_poseRetryAt) return;
        const std::string why = installHook(H_POSE);
        if (!why.empty()) {
            if (++g_poseTries < 4 && why.find("stayed inside") != std::string::npos) {
                g_poseRetryAt = now + 5.0;
                util::log("bodyshape: pose hook not in place yet (%s): trying again in 5 s", why.c_str());
                return;
            }
            g_poseWhy = why;
            util::log("bodyshape: face, fit, bounce and standing can't run: %s", why.c_str());
            util::toast("Body Shape: face, fit and bounce aren't available: %s", i18n::tr(why).c_str());
            return;
        }
        attach(H_POSE, &poseCallback);
        g_poseOk = true;
    }
    if (hipShare >= 0.01f && !g_hipJobs) {
        g_hipJobs = true;  // tried once
        std::string why = installHook(H_COPY);
        if (why.empty()) why = installHook(H_POSEJOB);
        if (why.empty()) {
            attach(H_COPY, &copyJobCallback);
            attach(H_POSEJOB, &poseJobCallback);
        } else
            util::log("bodyshape: standing height: hair and lashes may not follow a taller body: %s", why.c_str());
    }
    bool again = changed;
    if (now >= g_nextBind) {
        g_nextBind = now + 1.0;
        Skel s;
        if (openSkel(ped, s) && (s.obj != g_boundSkel || s.n != g_boundSlots)) {
            g_boundSkel = s.obj, g_boundSlots = s.n;
            again = true;
        }
        if (std::fabs(g_hlOff.load() - std::min(0.45f, hipShare)) > 0.002f) again = true;
    }
    if (!again) return;
    // a drag moves a slider every frame: bind at most every 100 ms (the ring's set a pose thread still reads is safe)
    static double lastBind = -1;
    if (now - lastBind < 0.1) { g_bodyDirty = true; return; }
    lastBind = now;
    const bool face = faceBind(ped, sh), bounce = bounceBind(ped, sh), fit = fitBind(ped, sh);  // all three, whatever one says
    const bool ok = face && bounce && fit;
    hipBind(ped, hipShare >= 0.01f ? hipShare : 0.f);
    if (!ok && !g_said) {
        g_said = true;
        util::log("bodyshape: this body has no skeleton to shape yet (loading?): tried again in a second");
    }
}
#endif

}  // namespace

// ============================================================================================
//  Public
// ============================================================================================
bool thisGame(uint64_t base, bool* native) {
#if defined(_WIN32) && defined(_MSC_VER)
    uint32_t pe = 0, stamp = 0, size = 0;
    uint16_t sections = 0, optional = 0;
    if (!rd(base + 0x3C, pe) || pe < 0x40 || pe > 0x1000 || !rd(base + pe + 8, stamp) || !rd(base + pe + 0x18 + 0x38, size) || stamp != KEROSENE_GAME_BUILD) return false;
    if (native) *native = false;
    if (!rd(base + pe + 6, sections) || !rd(base + pe + 0x14, optional) || sections > 96) return false;
    // Not by the size: Tequila (0.7.2) writes the game's own there for as long as it loads mods, and we'd have made people of programs that it can't draw.
    bool more = false;
    for (size_t i = 0; i < sections; ++i) {
        uint32_t at = 0;
        if (rd(base + pe + 0x18 + optional + i * 40 + 12, at) && at >= kImageSize) more = true;
    }
    // Nor by the sections alone: Darner (2026.12.26) shows the game's own header, sections and all, as long as it runs. What Windows mapped behind the game's end stays.
    MEMORY_BASIC_INFORMATION behind{};
    if (VirtualQuery(reinterpret_cast<const void*>(base + kImageSize), &behind, sizeof behind) && behind.State == MEM_COMMIT && behind.Type == MEM_IMAGE &&
        reinterpret_cast<uint64_t>(behind.AllocationBase) == base) more = true;
    if (native) *native = more;
    if (size == kImageSize && !more) return true;
    // The game's own three big sections, first and as long as ever.
    static constexpr struct { char name[8]; uint32_t size, at; } kOwn[] = {{".text", 0x05F3F966, 0x00001000}, {".rdata", 0x008A0C0C, 0x05F41000}, {".data", 0x043EC398, 0x067E2000}};
    if (size < kImageSize || !more) return false;
    for (size_t i = 0; i < std::size(kOwn); ++i) {
        uint8_t now[16] = {};
        if (!peek(base + pe + 0x18 + optional + i * 40, now, sizeof now) || memcmp(now, &kOwn[i], sizeof now)) return false;
    }
    return true;
#else
    if (native) *native = false;
    return base != 0;
#endif
}
bool supported(std::string* why) {
#if defined(_WIN32) && defined(_MSC_VER)
    const bool ok = check();
    if (!ok && why) *why = g_why;
    return ok;
#else
    if (g_simOn) return true;
    if (why) *why = "needs game build 1.0.2.1";
    return false;
#endif
}
void simSet(bool on, int who) {
    g_simOn = on;
    g_simWho = who == JASON ? JASON : LUCIA;
}

void tick(double now) {
    load();
    if (g_dirtySave && now >= g_saveAt) {
        g_dirtySave = false;
        save();
    }
#if defined(_WIN32) && defined(_MSC_VER)
    if (!check()) return;
    if (g_coreFault.load()) {
        static bool told = false;
        if (!told) {
            told = true;
            util::log("bodyshape: a game call faulted: Body Shape is off until you restart");
            util::toast("Body Shape: a game call failed; it's off until you restart (ViceHook.log)");
        }
        return;
    }
    if (g_poseFault.load() == 1) {
        g_poseFault.store(2);
        util::log("bodyshape: a fault inside the game's pose: face, fit, bounce and standing are off until you restart");
        util::toast("Body Shape: face, fit and bounce switched off after a fault (ViceHook.log)");
    }
    // Nothing set for either character and nothing of ours on the game: nothing to do (not even asking who is played).
    if (!anyActive(g_s[0]) && !anyActive(g_s[1]) && g_written.empty() && !g_sizeWritten && !g_face.live.load() && !g_bounce.live.load() &&
        !g_fit.live.load() && g_hlOff.load() == 0)
        return;
    const int who = playedWho();
    const int was = g_who;
    g_who = who;
    if (who != was && g_root >= 0) {
        const int m = ui::currentMenu();
        bool ours = m == g_root || m == g_faceMenu || m == g_fitMenu || m == g_bounceMenu;
        for (int g : g_groupMenu) ours = ours || m == g;
        for (int g : g_faceSect) ours = ours || m == g;
        if (ours) ui::refresh();
    }
    if (who < 0) {  // another model: its skeleton isn't shaped
        if (g_face.live.load() || g_bounce.live.load() || g_fit.live.load()) {
            g_face.live.store(nullptr);
            g_bounce.live.store(nullptr);
            g_fit.live.store(nullptr);
        }
        g_hlOff.store(0);
        return;
    }
    Shape& sh = g_s[who];
    const uintptr_t ped = uintptr_t(pedObject());
    if (!ped) return;
    if (ped != g_ped || who != g_pedWho) {
        // Jason and Lucia can share one ped: what was written for the one played before goes back to that one's own
        if (ped == g_ped && g_pedWho >= 0 && !g_written.empty()) {
            const uintptr_t store = storeOf(ped);
            for (const auto& w : g_written) {
                auto b = g_s[g_pedWho].base.find(w.first);
                if (store && b != g_s[g_pedWho].base.end()) guardedSet(store, w.first, b->second);
            }
        }
        if (ped == g_ped && g_pedWho >= 0 && g_sizeWritten && g_s[g_pedWho].own > 0) sizeSet(ped, g_s[g_pedWho].own - 1.f);
        g_written.clear();
        g_fights.clear();
        g_letGo.clear();
        g_sizeWritten = false;
        g_ped = ped, g_pedWho = who;
        g_boundSkel = 0;
        g_bodyDirty = true;
        g_baseRead = false;
    }
    // the character's own size and body, read the first time something is set, before anything of ours is on them
    // (kept in bodyshape.ini, so later starts and an Insert reload use the same)
    if (sh.own <= 0 && anyActive(sh)) {
        const float s = sizeNow(ped);
        if (s > 0.8f && s < 1.25f) {
            sh.own = s;
            util::log("bodyshape: %s's own size is %.3f", whoName(who), s);
            touch();
        }
    }
    if (!g_baseRead && anyBody(sh)) {
        if (const uintptr_t store = storeOf(ped)) {
            readBase(store, sh, who);
            g_baseRead = true;
        }
    }
    if (g_bodyDirty) {  // a slider moved: controls the game took back are tried again
        g_letGo.clear();
        g_fights.clear();
    }
    if ((anyBody(sh) && g_baseRead) || !g_written.empty()) applyBody(ped, sh, now);
    // size: held every frame (the game puts its own back); back to the character's own once. Not before the
    // character's own size is known (it's the floor).
    const float own = sh.own > 0 ? sh.own : 1.f;
    const float want = std::min(kMaxSize, std::max(own, own * sh.size / 100.f));
    if (sh.own > 0 && want > own + 1e-4f) {
        sizeSet(ped, want - 1.f);
        g_sizeWritten = true;
    } else if (g_sizeWritten) {
        sizeSet(ped, own - 1.f);
        g_sizeWritten = false;
    }
    const bool changed = g_bodyDirty || g_faceDirty || g_fitDirty || g_bounceDirty;
    g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = false;
    applyPose(ped, sh, now, changed);
#else
    (void)now;
#endif
}

void off() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (g_state > 0 && g_ped && g_pedWho >= 0) {
        if (const uintptr_t store = storeOf(g_ped))
            for (const auto& w : g_written) {
                auto b = g_s[g_pedWho].base.find(w.first);
                if (b != g_s[g_pedWho].base.end()) guardedSet(store, w.first, b->second);
            }
        if (g_sizeWritten && g_s[g_pedWho].own > 0) sizeSet(g_ped, g_s[g_pedWho].own - 1.f);
        util::log("bodyshape: the character's own body put back");
    }
    g_written.clear();
    g_sizeWritten = false;
    g_face.live.store(nullptr);
    g_bounce.live.store(nullptr);
    g_fit.live.store(nullptr);
    g_hlOff.store(0);
    g_ped = 0;
    g_pedWho = -1;
#endif
    if (g_dirtySave) {
        g_dirtySave = false;
        save();
    }
}

void shutdown(bool processExit) {
#if defined(_WIN32) && defined(_MSC_VER)
    // DllMain: no game calls. The stubs stay (they're never freed); only our callbacks go, once no thread is inside
    // them. When the whole game is exiting its other threads are gone already: nothing to wait for.
    g_face.live.store(nullptr);
    g_bounce.live.store(nullptr);
    g_fit.live.store(nullptr);
    g_hlOff.store(0);
    if (g_state > 0) detachAll(!processExit);
#else
    (void)processExit;
#endif
}

// ============================================================================================
//  A place on anybody's body (Enhanced Gore, wounds.cpp)
// ============================================================================================
#if defined(_WIN32) && defined(_MSC_VER)
namespace {
// The bones the pieces of a body run along, each to the next one of its chain.
struct PieceBone { const char* name; wound::Part part; int8_t limb = -1; };  // limb: what comes off there (BodyPlace)
const PieceBone kPieces[] = {
    {"SKEL_Pelvis", wound::Torso}, {"SKEL_Spine0", wound::Torso}, {"SKEL_Spine1", wound::Torso}, {"SKEL_Spine2", wound::Torso},
    {"SKEL_Spine3", wound::Torso}, {"SKEL_Spine4", wound::Torso}, {"SKEL_Spine5", wound::Torso}, {"SKEL_Spine6", wound::Torso},
    {"SKEL_Neck0", wound::Neck, 1}, {"SKEL_Neck1", wound::Neck, 1}, {"SKEL_Head", wound::Head, 0}, {nullptr, wound::Torso},
    {"SKEL_L_Clavicle", wound::Torso}, {"SKEL_L_UpperArm", wound::Arm, 5}, {"SKEL_L_Forearm", wound::Arm, 4}, {"SKEL_L_Hand", wound::Arm, 3}, {nullptr, wound::Torso},
    {"SKEL_R_Clavicle", wound::Torso}, {"SKEL_R_UpperArm", wound::Arm, 8}, {"SKEL_R_Forearm", wound::Arm, 7}, {"SKEL_R_Hand", wound::Arm, 6}, {nullptr, wound::Torso},
    {"SKEL_L_Thigh", wound::Leg, 11}, {"SKEL_L_Calf", wound::Leg, 10}, {"SKEL_L_Foot", wound::Leg, 9}, {"SKEL_L_Toe0", wound::Leg, 9}, {nullptr, wound::Torso},
    {"SKEL_R_Thigh", wound::Leg, 14}, {"SKEL_R_Calf", wound::Leg, 13}, {"SKEL_R_Foot", wound::Leg, 12}, {"SKEL_R_Toe0", wound::Leg, 12},
};
constexpr int kPieceCount = int(sizeof(kPieces) / sizeof(kPieces[0]));

// One of those bones now: where it is in the world, and in the standing pose the body's meshes are made in (the
// skeleton data's +0x30: a 4x4 per bone, row vectors, from that pose into the bone).
struct PieceAt {
    int bone = -1;
    float o[3] = {}, q[4] = {}, in[12] = {}, back[9] = {};
    wound::Vec stand;  // in the standing pose
    wound::Vec toStand(const float* w, float size) const {
        const float d[3] = {w[0] - o[0], w[1] - o[1], w[2] - o[2]}, c[4] = {-q[0], -q[1], -q[2], q[3]};
        float v[3];
        qrot(c, d, v);
        const float l[3] = {v[0] / size - in[9], v[1] / size - in[10], v[2] / size - in[11]};
        return {l[0] * back[0] + l[1] * back[3] + l[2] * back[6], l[0] * back[1] + l[1] * back[4] + l[2] * back[7],
                l[0] * back[2] + l[1] * back[5] + l[2] * back[8]};
    }
};
bool pieceAt(const Skel& s, uintptr_t binds, const char* name, PieceAt* p) {
    p->bone = boneIndex(s.obj, name);
    float m[16];
    if (p->bone < 0 || p->bone >= int(s.n0) || !peek(binds + size_t(p->bone) * 64, m, sizeof m)) return p->bone = -1, false;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 3; ++j) p->in[i * 3 + j] = m[i * 4 + j];
    const float* a = p->in;
    const float det = a[0] * (a[4] * a[8] - a[5] * a[7]) - a[1] * (a[3] * a[8] - a[5] * a[6]) + a[2] * (a[3] * a[7] - a[4] * a[6]);
    if (!std::isfinite(det) || std::fabs(det) < 1e-4f || !worldPos(s.obj, p->bone, p->o) || !worldRot(s.obj, p->bone, p->q)) return p->bone = -1, false;
    const float k = 1.f / det;
    const float b[9] = {(a[4] * a[8] - a[5] * a[7]) * k, (a[2] * a[7] - a[1] * a[8]) * k, (a[1] * a[5] - a[2] * a[4]) * k,
                        (a[5] * a[6] - a[3] * a[8]) * k, (a[0] * a[8] - a[2] * a[6]) * k, (a[2] * a[3] - a[0] * a[5]) * k,
                        (a[3] * a[7] - a[4] * a[6]) * k, (a[1] * a[6] - a[0] * a[7]) * k, (a[0] * a[4] - a[1] * a[3]) * k};
    memcpy(p->back, b, sizeof b);
    p->stand = p->toStand(p->o, 1.f);
    return true;
}
struct Pieces {
    PieceAt at[kPieceCount];
    float size = 1.f;
    int next(int i) const {  // the next bone of its chain this skeleton has, -1 none
        for (int j = i + 1; j < kPieceCount && kPieces[j].name; ++j)
            if (at[j].bone >= 0) return j;
        return -1;
    }
    int before(int i) const {
        for (int j = i - 1; j >= 0 && kPieces[j].name; --j)
            if (at[j].bone >= 0) return j;
        return -1;
    }
};
bool piecesOf(uint64_t ped, Pieces* out) {
    Skel s;
    uintptr_t sd = 0, binds = 0;
    if (!check() || !g_poseWhy.empty() || !openSkel(uintptr_t(ped), s) || !rd(s.obj + 0x18, sd) || !rd(sd + 0x30, binds) || binds < 0x10000) return false;
    float more = 0;  // the body's size (Size, at the top of this file)
    if (rd(uintptr_t(ped) + 0x40 + 0x1C, more) && std::isfinite(more) && std::fabs(more) < 0.5f) out->size = 1.f + more;
    int n = 0;
    for (int i = 0; i < kPieceCount; ++i)
        if (kPieces[i].name && pieceAt(s, binds, kPieces[i].name, &out->at[i])) ++n;
    return n >= 12;
}
}  // namespace

// How far a place is from a bone's line, 1 at the skin: `from` the line's nearest place to it, `along` the line. Past a
// torso's end counts double, and a shoulder is thinner than the chest: a hit on a bowed head isn't one on what's under it.
static float missOf(int piece, wound::Vec from, wound::Vec along) {
    switch (kPieces[piece].part) {
    case wound::Neck: return wound::length(from) / 0.075f;  // (what the game feels hits on is thicker there than the skin)
    case wound::Arm: return wound::length(from) / 0.045f;
    case wound::Leg: return wound::length(from) / 0.075f;
    default: break;
    }
    const wound::Vec way = wound::unit(along, {0, 0, 1});
    const float past = wound::dot(from, way), thick = strstr(kPieces[piece].name, "Clavicle") ? 0.1f : 0.17f;
    return std::hypot(wound::length(from - way * past) / thick, past / 0.08f);
}
// The same for a head, from its bone in the standing pose: 16 cm wide, 23 deep and 25 high.
static float headMiss(wound::Vec from) { return wound::length({from.x / 0.080f, (from.y - 0.005f) / 0.115f, (from.z - 0.055f) / 0.125f}); }
bool bodyPlace(uint64_t ped, const float world[3], BodyPlace* out) {
    using wound::Vec;
    Pieces p;
    if (!piecesOf(ped, &p)) return false;
    int best = -1;
    float bestMiss = 1e9f, bestT = 0;
    for (int i = 0; i < kPieceCount; ++i) {
        if (!kPieces[i].name || p.at[i].bone < 0) continue;
        const PieceAt& a = p.at[i];
        const int j = p.next(i);
        float t = 0, miss = 0;
        if (kPieces[i].part == wound::Head) {
            miss = headMiss(a.toStand(world, p.size) - a.stand);
        } else if (j >= 0) {
            const Vec w{world[0], world[1], world[2]}, o{a.o[0], a.o[1], a.o[2]}, e{p.at[j].o[0], p.at[j].o[1], p.at[j].o[2]};
            const Vec along = e - o;
            t = std::min(1.f, std::max(0.f, wound::dot(w - o, along) / std::max(1e-6f, wound::dot(along, along))));
            miss = missOf(i, w - (o + along * t), along);
        } else {  // a hand: 8 cm on from its bone; a toe: at its bone
            const Vec from{world[0] - a.o[0], world[1] - a.o[1], world[2] - a.o[2]};
            const float d = wound::length(from), reach = kPieces[i].part == wound::Arm ? 0.05f : 0.f;
            miss = d > reach ? missOf(i, from * ((d - reach) / d), {}) : 0.f;
        }
        if (miss < bestMiss) bestMiss = miss, best = i, bestT = t;
    }
    if (best < 0 || bestMiss > 2.5f) return false;
    // The collar bones: their outer half is the shoulder, which is the arm's. What's nearer to the neck is the chest's, but goes with
    // the spine: a collar bone moves with its arm.
    const bool collar = strstr(kPieces[best].name, "Clavicle") != nullptr;
    int carrier = best;
    for (int i = 0; collar && i < kPieceCount; ++i)
        if (kPieces[i].name && !strncmp(kPieces[i].name, "SKEL_Spine", 10) && p.at[i].bone >= 0) carrier = i;
    // Skin near a joint follows both bones: the middle of a bone follows it alone, its ends half the one beside it.
    const PieceAt& a = p.at[best];
    const int other = kPieces[best].part == wound::Head ? -1 : bestT > 0.5f ? p.next(best) : p.before(best);
    Vec at = a.toStand(world, p.size);
    if (other >= 0) at = at + (p.at[other].toStand(world, p.size) - at) * std::fabs(bestT - 0.5f);
    out->part = kPieces[best].part;
    out->limb = kPieces[best].limb;
    if (collar && bestT > 0.5f) out->part = wound::Arm, out->limb = strstr(kPieces[best].name, "_L_") ? 5 : 8;
    out->bone = p.at[carrier].bone;
    out->at = at;
    out->neck = 0;
    for (int i = 0; i < kPieceCount && !out->neck; ++i)
        if (kPieces[i].part == wound::Neck && kPieces[i].name && p.at[i].bone >= 0) out->neck = p.at[i].stand.z;
    memcpy(out->toBone, p.at[carrier].in, sizeof out->toBone);
    out->miss = bestMiss;
    out->world = {world[0], world[1], world[2]};
    for (int i = 0; i < 3; ++i) qrot(p.at[carrier].q, p.at[carrier].in + i * 3, out->turn + i * 3);
    return std::isfinite(at.x + at.y + at.z);
}
// The bones that carry a torso's skin, and which side of it: 0 the side they're on, 1 the front, 2 the back.
struct SkinBone { const char* name; int side; };
static const SkinBone kSkinBones[] = {
    {"BM_Stomach_low", 0}, {"BM_Stomach_L_low", 0}, {"BM_Stomach_R_low", 0}, {"BM_Stomach", 0}, {"BM_StomachUpper", 0}, {"BM_Cleavage", 1}, {"BM_pelvisFront", 1}, {"BM_pelvisRear", 2},
    {"BM_L_Butt", 2}, {"BM_R_Butt", 2}, {"BM_L_Pelvis", 0}, {"BM_R_Pelvis", 0}, {"BM_L_Spine0", 0}, {"BM_R_Spine0", 0}, {"BM_RearSpine0", 0}, {"BM_L_RearSpine0", 0}, {"BM_R_RearSpine0", 0},
    {"BM_L_Spine1", 0}, {"BM_R_Spine1", 0}, {"BM_RearSpine1", 0}, {"BM_L_Spine2", 0}, {"BM_R_Spine2", 0}, {"BM_RearSpine2", 0}, {"BM_L_Spine3", 0}, {"BM_R_Spine3", 0}, {"BM_RearSpine3", 0},
    {"BM_L_Spine4", 0}, {"BM_R_Spine4", 0}, {"BM_RearSpine4", 0}, {"BM_RearSpine5", 0}, {"BM_L_Bot_Breast", 0}, {"BM_R_Bot_Breast", 0}, {"BM_L_Breast", 0}, {"BM_R_Breast", 0},
    {"BM_L_PectoralisLo", 0}, {"BM_R_PectoralisLo", 0}, {"BM_L_Pectoralis", 0}, {"BM_R_Pectoralis", 0}, {"BM_L_Armpit", 0}, {"BM_R_Armpit", 0}};
// ---- one limb of somebody (limbs.cpp) ----------------------------------------------------------
// A limb that lies about is a copy of the person it came off, of whom nothing else is drawn. The bones that don't belong to it all stand at the joint it
// came off at and have no size, so skin and clothes between them and the limb close over it there. That's written when the game brings the copy's record
// up to date, on its own threads: the pose is made by then, and the matrices worked out from it for the card are not.
// A skeleton also has a list of hidden bones, one bit each, behind its table of slots (it's how the game hides what comes off: 0x0006E9F0 marks a bone,
// all that hang on it and the clothes' bones that go with them; 0x019B86A0 takes that back). It says which bones belong to a limb; and while the copy's
// clothes change, all of it is hidden, or a whole person would stand there for a moment.
namespace {
constexpr uint32_t kSeeBone = 0x019B86A0;
constexpr uint8_t kSeeBoneBytes[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x63, 0x81, 0xD8, 0x01, 0x00, 0x00};
constexpr int kMostBones = 4096;
uint32_t* hiddenOf(const Skel& s) { return reinterpret_cast<uint32_t*>(s.slotTab() + size_t(s.count) * 4); }
// The rig and the clothes: each one's skeleton data, and where its bones begin among all of them.
bool wornBy(const Skel& s, std::vector<std::pair<uint64_t, int>>* out) {
    uint32_t parts = 0;
    int from = 0;
    if (!rd(s.obj + 0x14, parts) || !parts || parts > 48) return false;
    for (uint32_t k = 0; k < parts; ++k) {
        uint64_t data = 0;
        uint16_t n = 0;
        if (!rd(s.obj + 0x18 + 8 * size_t(k), data) || data < 0x10000 || !rd(data + 0x6C, n)) return false;
        out->push_back({data, from});
        from += n;
    }
    return from == int(s.count);
}
// A rig's bone by its name's hash: the table for that in its skeleton data (+0x18 how many places, a power of two, +0x20 a hash and a bone each).
int rigBone(uintptr_t data, uint32_t name) {
    uint32_t places = 0;
    uintptr_t at = 0;
    if (!rd(data + 0x18, places) || !rd(data + 0x20, at) || !places || places > 65536 || (places & (places - 1))) return -1;
    for (uint32_t i = name & (places - 1), n = 0; n < places; ++n, i = (i + 1) & (places - 1)) {
        uint32_t e[2] = {};
        if (!peek(at + size_t(i) * 8, e, sizeof e) || e[0] == 0xFFFFFFFFu) return -1;
        if (e[0] == name) return int(e[1]);
    }
    return -1;
}
int heldBone(const Held& h, const char* name) {
    const int b = h.worn.empty() ? -1 : rigBone(uintptr_t(h.worn[0].first), util::joaat(name));
    return b < int(h.bones.size()) ? b : -1;
}
struct Into { float r[3][3], t[3]; };  // from the pose the meshes are made in into a bone's space: x' = x * r + t
bool intoAt(uintptr_t at, Into* o) {
    float m[16];
    if (at < 0x10000 || !peek(at, m, sizeof m)) return false;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) o->r[i][j] = m[i * 4 + j];
    for (int j = 0; j < 3; ++j) o->t[j] = m[12 + j];
    return true;
}
bool intoBone(const Skel& s, uintptr_t rig, uintptr_t clothes, int bone, Into* o) {
    return intoAt(bone < int(s.n0) ? rig + size_t(bone) * 64 : clothes + size_t(bone - int(s.n0)) * 64, o);
}
// Where bone i is when only bone j's place is known: as far from it as in the pose the meshes are made in.
BonePlace beside(const BonePlace& j, const Into& ii, const Into& ij) {
    float r[3][3] = {}, t[3];  // from i's space into j's: x' = x * r + t
    for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 3; ++b)
            for (int k = 0; k < 3; ++k) r[a][b] += ii.r[k][a] * ij.r[k][b];
    for (int b = 0; b < 3; ++b) t[b] = ij.t[b] - (ii.t[0] * r[0][b] + ii.t[1] * r[1][b] + ii.t[2] * r[2][b]);
    float q[4];
    const float m00 = r[0][0], m11 = r[1][1], m22 = r[2][2], sum = m00 + m11 + m22;
    if (sum > 0) {
        const float s = std::sqrt(sum + 1) * 2;
        q[3] = s / 4, q[0] = (r[1][2] - r[2][1]) / s, q[1] = (r[2][0] - r[0][2]) / s, q[2] = (r[0][1] - r[1][0]) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(std::max(1e-6f, 1 + m00 - m11 - m22)) * 2;
        q[3] = (r[1][2] - r[2][1]) / s, q[0] = s / 4, q[1] = (r[1][0] + r[0][1]) / s, q[2] = (r[2][0] + r[0][2]) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(std::max(1e-6f, 1 + m11 - m00 - m22)) * 2;
        q[3] = (r[2][0] - r[0][2]) / s, q[0] = (r[1][0] + r[0][1]) / s, q[1] = s / 4, q[2] = (r[2][1] + r[1][2]) / s;
    } else {
        const float s = std::sqrt(std::max(1e-6f, 1 + m22 - m00 - m11)) * 2;
        q[3] = (r[0][1] - r[1][0]) / s, q[0] = (r[2][0] + r[0][2]) / s, q[1] = (r[2][1] + r[1][2]) / s, q[2] = s / 4;
    }
    BonePlace o = j;
    const float v[3] = {t[0] * j.size[0], t[1] * j.size[1], t[2] * j.size[2]};
    qrot(j.q, v, o.at);
    for (int k = 0; k < 3; ++k) o.at[k] += j.at[k];
    qmul(j.q, q, o.q);
    return o;
}
// A copy of whom one limb is drawn, for the game's threads. Changed only while its ped is 0 and nobody reads.
struct Kept {
    std::atomic<uint64_t> ped{0};
    std::atomic<int> readers{0};       // the game's threads that are at it now
    uint32_t count = 0;                // bones its skeleton had
    bool none = false;                 // nothing of it is drawn
    float joint[3] = {};
    std::vector<uint16_t> bones;
    std::vector<BonePlace> how;
    // Hair goes by where the game's own animation has the head, not by where it's drawn. So all of a head is moved (q, t) to where that is, and the copy itself
    // the other way (limbShift).
    int head = -1;                     // its bone, or -1
    BonePlace headHeld;
    float q[4] = {0, 0, 0, 1}, t[3] = {};
    std::atomic<uint32_t> turn{0};     // odd while `now` is written; 0: never
    float now[8] = {};                 // the animation's place of the head: turn and move
};
Kept g_kept[64];
std::atomic<int> g_keptTop{0}, g_keptFault{0};
void write(Kept& k, uintptr_t ped) {
    Skel s;
    if (!openSkel(ped, s)) return;
    __try {
        uint32_t* const hidden = hiddenOf(s);
        const size_t bytes = size_t((s.count + 31) / 32) * 4;
        if (s.count != k.count) {
            memset(hidden, 0xFF, bytes);
            return;
        }
        float* const at = reinterpret_cast<float*>(s.buf + size_t(s.n + 1) * 48);
        const int16_t* const slot = reinterpret_cast<const int16_t*>(s.slotTab());
        const bool moved = k.head >= 0;
        if (moved && slot[k.head] >= 0 && slot[k.head] < s.n) {
            const uint32_t turn = k.turn.load(std::memory_order_relaxed);
            k.turn.store(turn + 1, std::memory_order_release);
            std::atomic_thread_fence(std::memory_order_release);
            memcpy(k.now, at + size_t(slot[k.head]) * 12, sizeof k.now);
            k.turn.store(turn + 2, std::memory_order_release);
        }
        memset(hidden, k.none ? 0xFF : 0, bytes);
        if (k.none) return;
        float joint[3] = {k.joint[0], k.joint[1], k.joint[2]};
        if (moved) {
            qrot(k.q, k.joint, joint);
            for (int i = 0; i < 3; ++i) joint[i] += k.t[i];
        }
        for (int i = 0; i < s.n; ++i) {
            float* const p = at + size_t(i) * 12;
            p[4] = joint[0], p[5] = joint[1], p[6] = joint[2], p[8] = p[9] = p[10] = 0;
        }
        const uint16_t* const bone = k.bones.data();
        const BonePlace* const how = k.how.data();
        for (size_t j = 0, n = k.bones.size(); j < n; ++j) {
            const int i = slot[bone[j]];
            if (i < 0 || i >= s.n) continue;
            float* const p = at + size_t(i) * 12;
            memcpy(p, &how[j], sizeof(BonePlace));
            if (!moved) continue;
            qmul(k.q, how[j].q, p);
            qrot(k.q, how[j].at, p + 4);
            for (int v = 0; v < 3; ++v) p[4 + v] += k.t[v];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_keptFault.store(1);
    }
}
void quiet(Kept& k) {  // nobody on the game's threads uses it when this returns
    k.ped.store(0, std::memory_order_seq_cst);
    while (k.readers.load(std::memory_order_seq_cst) > 0) YieldProcessor();
}
bool belong(const Skel& s, int bone, uint32_t* seen, size_t words) {  // which bones go with this one, by the game's own list, which is put back at once
    static uint32_t was[kMostBones / 32];
    uint32_t* const hidden = hiddenOf(s);
    __try {
        for (size_t i = 0; i < words; ++i) was[i] = hidden[i], hidden[i] = 0xFFFFFFFFu;
        reinterpret_cast<void (*)(uintptr_t, int)>(g_base + kSeeBone)(s.obj, bone);
        for (size_t i = 0; i < words; ++i) seen[i] = ~hidden[i], hidden[i] = was[i];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace
// Where the game has somebody now: their three axes, and their place within a square of the map (32 m; its height is the world's).
bool placeNow(uint64_t ped, float out[16]) { return ped && check() && peek(uintptr_t(ped) + 0x40, out, 16 * sizeof(float)); }
bool held(uint64_t ped, Held* out) {
    Skel s;
    *out = Held{};
    uintptr_t rig = 0, clothes = 0, data = 0;
    if (!check() || !openSkel(uintptr_t(ped), s) || s.count > kMostBones || !wornBy(s, &out->worn) || !peek(uintptr_t(ped) + 0x40, out->place, sizeof out->place)) return false;
    rd(s.obj + 0x18, data), rd(data + 0x30, rig), rd(s.obj + 0x1A0, clothes);
    std::vector<BonePlace> slots(size_t(s.n));
    std::vector<int16_t> table(size_t(s.count) * 2);  // each bone's slot, then the bone it goes with when it has none
    if (!peek(s.buf + size_t(s.n + 1) * 48, slots.data(), slots.size() * 48) || !peek(s.slotTab(), table.data(), table.size() * 2)) return false;
    out->bones.resize(s.count);
    for (int i = 0; i < int(s.count); ++i) {
        int slot = table[size_t(i)];
        if (slot >= 0 && slot < s.n) {
            out->bones[size_t(i)] = slots[size_t(slot)];
            continue;
        }
        const int with = table[size_t(s.count) + size_t(i)];
        slot = with >= 0 && with < int(s.count) ? table[size_t(with)] : -1;
        Into a, b;
        if (slot >= 0 && slot < s.n && intoBone(s, rig, clothes, i, &a) && intoBone(s, rig, clothes, with, &b)) out->bones[size_t(i)] = beside(slots[size_t(slot)], a, b);
    }
    out->size = std::isfinite(out->place[7]) && std::fabs(out->place[7]) < 0.5f ? 1.f + out->place[7] : 1.f;
    // What the game keeps there is the place within a square of the map. The world's is worked out from a bone, whose place it gives in the world.
    float* const p = out->place;
    float o[3];
    const int from = boneIndex(s.obj, "SKEL_Pelvis");
    if (from < 0 || !worldPos(s.obj, from, o)) return false;
    const float* const b = out->bones[size_t(from)].at;
    for (int k = 0; k < 3; ++k) p[12 + k] = o[k] - (p[k] * b[0] + p[4 + k] * b[1] + p[8 + k] * b[2]) * out->size;
    return std::isfinite(p[0] + p[5] + p[10] + p[12] + p[13] + p[14]);
}
wound::Vec heldAt(const Held& h, const char* bone, bool* found) {
    const int b = heldBone(h, bone);
    if (found) *found = b >= 0;
    if (b < 0) return {};
    const float* const p = h.bones[size_t(b)].at;
    return {p[0], p[1], p[2]};
}
wound::Vec heldWay(const Held& h, const char* bone, wound::Vec stand) {
    Into in;
    uintptr_t binds = 0;
    const int b = heldBone(h, bone);
    if (b < 0 || !rd(uintptr_t(h.worn[0].first) + 0x30, binds) || !intoAt(binds + size_t(b) * 64, &in)) return stand;
    const float v[3] = {stand.x, stand.y, stand.z};
    float own[3] = {}, out[3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) own[j] += v[i] * in.r[i][j];
    qrot(h.bones[size_t(b)].q, own, out);
    return {out[0], out[1], out[2]};
}
bool onlyLimb(uint64_t copy, const char* bone, const Held& how, const char* head, const char* less, bool drawn) {
    static int state = 0;  // the game's routine: 0 not looked at, 1 it's there, -1 it isn't
    if (!check() || g_keptFault.load()) return false;
    if (!state) {
        uint8_t b[sizeof kSeeBoneBytes] = {};
        state = peek(g_base + kSeeBone, b, sizeof b) && !memcmp(b, kSeeBoneBytes, sizeof b) ? 1 : -1;
    }
    Skel s;
    std::vector<std::pair<uint64_t, int>> mine;
    if (state < 0 || !openSkel(uintptr_t(copy), s) || s.count > kMostBones || !wornBy(s, &mine) || how.worn.empty()) return false;
    const int root = boneIndex(s.obj, bone);
    static uint32_t seen[kMostBones / 32];
    if (root < 0 || !belong(s, root, seen, (s.count + 31) / 32)) return false;
    // Fat people and a few of the story's have a rig of their own. The copy's bones of the same names are put so that they do to the meshes what theirs do.
    const uintptr_t ours = uintptr_t(mine[0].first), theirs = uintptr_t(how.worn[0].first);
    uintptr_t ourBinds = 0, theirBinds = 0, clothes = 0;
    if (!rd(ours + 0x30, ourBinds) || !rd(s.obj + 0x1A0, clothes)) return false;
    std::vector<int> same;
    if (ours != theirs) {
        uint32_t places = 0;
        uintptr_t table = 0;
        if (!rd(ours + 0x18, places) || places > 65536 || !rd(ours + 0x20, table) || !rd(theirs + 0x30, theirBinds)) return false;
        same.assign(s.n0, -1);
        for (uint32_t i = 0; i < places; ++i) {
            uint32_t e[2] = {};
            if (peek(table + size_t(i) * 8, e, sizeof e) && e[0] != 0xFFFFFFFFu && e[1] < s.n0) same[e[1]] = rigBone(theirs, e[0]);
        }
    }
    const auto place = [&](int bone, BonePlace* p) {  // of the rig
        const int there = same.empty() ? bone : same[size_t(bone)];
        if (bone >= int(s.n0) || there < 0 || there >= int(how.bones.size())) return false;
        *p = how.bones[size_t(there)];
        Into a, b;
        if (!same.empty() && intoAt(ourBinds + size_t(bone) * 64, &a) && intoAt(theirBinds + size_t(there) * 64, &b)) *p = beside(*p, a, b);
        return true;
    };
    BonePlace joint, end, top;
    if (!place(root, &joint)) return false;
    Kept* k = nullptr;
    int at = -1;
    for (int i = 0; i < int(std::size(g_kept)); ++i)
        if (g_kept[i].ped.load() == copy || (at < 0 && !g_kept[i].ped.load() && g_kept[i].bones.empty())) at = i, k = &g_kept[i];
    if (!k) return false;
    static uint32_t gone[kMostBones / 32];
    const int off = less ? boneIndex(s.obj, less) : -1;
    const bool cut = off >= 0 && place(off, &end) && belong(s, off, gone, (s.count + 31) / 32);
    end.size[0] = end.size[1] = end.size[2] = 0;
    std::vector<uint16_t> bones;
    std::vector<BonePlace> places;
    for (int i = 0; i < int(s.count); ++i) {
        if (!(seen[i / 32] >> (i % 32) & 1)) continue;
        if (cut && (gone[i / 32] >> (i % 32) & 1)) {
            bones.push_back(uint16_t(i)), places.push_back(end);
            continue;
        }
        BonePlace p;
        if (i < int(s.n0) && place(i, &p)) {
            bones.push_back(uint16_t(i)), places.push_back(p);
            continue;
        }
        // A garment's bone: as the garment is made, on the bone of the body that it hangs on. On the person it may be flung about at the moment (a cord, a wide trouser
        // leg), and would stay like that for good; and theirs isn't always the very same garment (police trousers: all of it hung from the hip like a rag).
        int on = i;
        for (int steps = 0; steps < 60 && on >= 0; ++steps) {
            on = parentOf(s, on);
            if (on >= 0 && on < int(s.n0) && place(on, &p)) break;
        }
        if (on < 0 || on >= int(s.n0)) on = root, p = joint;
        Into a, b;
        if (intoBone(s, ourBinds, clothes, i, &a) && intoBone(s, ourBinds, clothes, on, &b)) p = beside(p, a, b);
        bones.push_back(uint16_t(i)), places.push_back(p);
    }
    const int anchor = head ? boneIndex(s.obj, head) : -1;
    const bool first = k->ped.load() != copy || !k->count;
    quiet(*k);
    k->head = anchor >= 0 && place(anchor, &top) ? anchor : -1;
    k->headHeld = top;
    if (first) {
        k->q[0] = k->q[1] = k->q[2] = k->t[0] = k->t[1] = k->t[2] = 0, k->q[3] = 1;
        const int slot = k->head >= 0 ? slotOf(s, k->head) : -1;
        k->turn.store(slot >= 0 && peek(s.buf + size_t(s.n + 1 + slot) * 48, k->now, sizeof k->now) ? 2 : 0);
    }
    k->count = s.count, k->none = !drawn;
    memcpy(k->joint, joint.at, sizeof k->joint);
    k->bones.swap(bones), k->how.swap(places);
    k->ped.store(copy, std::memory_order_seq_cst);
    if (at >= g_keptTop.load()) g_keptTop.store(at + 1);
    return true;
}
int bodyRods(uint64_t ped, uint64_t off, bool heavy, wound::Rod* out, int most) {
    using wound::Vec;
    Pieces p;
    if (!piecesOf(ped, &p)) return 0;
    int n = 0;
    for (int i = 0; i < kPieceCount && n < most; ++i) {
        const PieceBone& k = kPieces[i];
        if (!k.name || p.at[i].bone < 0) continue;
        if (k.limb >= 3 ? (off >> k.limb & (7u >> (k.limb % 3))) != 0 : k.limb >= 0 && (off & 3)) continue;  // it's off, or what it was on
        const int j = p.next(i), b = p.before(i);
        const Vec o{p.at[i].o[0], p.at[i].o[1], p.at[i].o[2]};
        const auto other = [&](int q) { return Vec{p.at[q].o[0], p.at[q].o[1], p.at[q].o[2]}; };
        wound::Rod r{o, j >= 0 ? other(j) : o, 0.15f, 0.15f};
        const bool ends = j < 0 || k.part == wound::Head;
        if (ends && b >= 0) r.b = o + wound::unit(o - other(b), {0, 0, 0}) * ((k.part == wound::Head ? 0.13f : k.part == wound::Arm ? 0.12f : 0.04f) * p.size);
        const int along = k.limb >= 3 ? 2 - k.limb % 3 : 0;  // 0 an upper arm or a thigh, 2 a hand or a foot
        if (k.part == wound::Head) r.ra = r.rb = 0.095f;
        else if (k.part == wound::Neck) r.ra = r.rb = 0.065f;
        else if (k.part == wound::Arm) r.ra = along == 0 ? 0.060f : along == 1 ? 0.047f : 0.035f, r.rb = along == 0 ? 0.047f : 0.035f;
        else if (k.part == wound::Leg) r.ra = along == 0 ? 0.095f : along == 1 ? 0.065f : 0.050f, r.rb = along == 0 ? 0.065f : 0.045f;
        else if (strstr(k.name, "Clavicle")) r.ra = 0.09f, r.rb = 0.07f;
        const float fat = p.size * (heavy && (k.part == wound::Torso || (k.part == wound::Leg && !along)) ? 1.5f : 1.f);
        r.ra *= fat, r.rb *= fat;
        out[n++] = r;
    }
    return n;
}
bool limbBone(uint64_t ped, const char* bone, const char* next, int* index, wound::Vec* to, LimbNow* now) {
    Pieces p;
    if (!piecesOf(ped, &p)) return false;
    int a = -1, b = -1;
    for (int i = 0; i < kPieceCount; ++i) {
        if (!kPieces[i].name || p.at[i].bone < 0) continue;
        if (!strcmp(kPieces[i].name, bone)) a = i;
        if (!strcmp(kPieces[i].name, next)) b = i;
    }
    if (a < 0 || b < 0) return false;
    const float* const m = p.at[a].in;
    const wound::Vec s = p.at[b].stand;
    *index = p.at[a].bone;
    *to = wound::Vec{s.x * m[0] + s.y * m[3] + s.z * m[6] + m[9], s.x * m[1] + s.y * m[4] + s.z * m[7] + m[10], s.x * m[2] + s.y * m[5] + s.z * m[8] + m[11]} * p.size;
    if (now) {
        const int c = p.before(a);
        const float* const o = p.at[a].o;
        now->at = {o[0], o[1], o[2]};
        now->away = c < 0 ? wound::Vec{0, 0, 1} : wound::unit({o[0] - p.at[c].o[0], o[1] - p.at[c].o[1], o[2] - p.at[c].o[2]}, {0, 0, 1});
        memcpy(now->q, p.at[a].q, sizeof now->q);
        if (!std::isfinite(o[0] + o[1] + o[2] + now->q[0] + now->q[1] + now->q[2] + now->q[3])) return false;
    }
    return std::isfinite(to->x + to->y + to->z);
}
bool holdsCopies() {
    const Hook* const h = g_sites[H_RECORD].h;
    return h && h->installed && h->cb && !g_keptFault.load();
}
void noneOfIt(uint64_t copy) {
    Kept* k = nullptr;
    int at = -1;
    for (int i = 0; i < int(std::size(g_kept)); ++i)
        if (g_kept[i].ped.load() == copy || (at < 0 && !g_kept[i].ped.load() && g_kept[i].bones.empty())) at = i, k = &g_kept[i];
    if (!k || !copy) return;
    quiet(*k);
    k->none = true, k->head = -1, k->count = 0;
    k->bones.assign(1, 0), k->how.assign(1, BonePlace{});
    k->ped.store(copy, std::memory_order_seq_cst);
    if (at >= g_keptTop.load()) g_keptTop.store(at + 1);
}
void allOfIt(uint64_t copy) {
    for (Kept& k : g_kept)
        if (k.ped.load() == copy) quiet(k), k.none = false, k.bones.clear(), k.how.clear();
}
bool limbShift(uint64_t copy, float q[4], float t[3]) {
    for (Kept& k : g_kept) {
        if (k.ped.load() != copy || k.head < 0) continue;
        float now[8];
        for (int tries = 0;; ++tries) {
            const uint32_t turn = k.turn.load(std::memory_order_acquire);
            memcpy(now, k.now, sizeof now);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (!turn || tries > 1000) return false;
            if (!(turn & 1) && k.turn.load(std::memory_order_relaxed) == turn) break;
        }
        const float back[4] = {-k.headHeld.q[0], -k.headHeld.q[1], -k.headHeld.q[2], k.headHeld.q[3]};
        float o[3];
        qmul(now, back, q);
        const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (!(len > 0.5f && len < 2.f)) return false;
        for (int i = 0; i < 4; ++i) q[i] /= len;
        qrot(q, k.headHeld.at, o);
        for (int i = 0; i < 3; ++i) t[i] = now[4 + i] - o[i];
        quiet(k);
        memcpy(k.q, q, sizeof k.q), memcpy(k.t, t, sizeof k.t);
        k.ped.store(copy, std::memory_order_seq_cst);
        return true;
    }
    return false;
}
void limbPose(uintptr_t ped) {
    const int top = g_keptTop.load(std::memory_order_relaxed);
    for (int i = 0; i < top; ++i) {
        Kept& k = g_kept[i];
        if (k.ped.load(std::memory_order_relaxed) != ped) continue;
        k.readers.fetch_add(1, std::memory_order_seq_cst);
        const bool still = k.ped.load(std::memory_order_seq_cst) == ped;  // (quiet empties it first and looks at the readers then)
        if (still) write(k, ped);
        k.readers.fetch_sub(1, std::memory_order_seq_cst);
        if (still) return;
    }
}
bool sizeOf(uint64_t ped, float size) { return std::fabs(sizeNow(uintptr_t(ped)) - size) < 1e-4f || sizeSet(uintptr_t(ped), size - 1.f, nullptr, true); }
bool recordHook(void (*cb)(uintptr_t record, uintptr_t ped)) {
    static std::string why;
    if (!check() || !why.empty()) return false;
    Hook*& h = g_sites[H_RECORD].h;
    if (!cb && !(h && h->installed)) return true;
    if (!h || !h->installed) {
        why = installHook(H_RECORD);
        if (why.find("stayed inside") != std::string::npos) return why.clear(), false;  // tried again
        if (!why.empty()) return util::log("bodyshape: no hook on people's records: %s", why.c_str()), false;
    }
    InterlockedExchangePointer(&h->cb, g_sites[H_RECORD].mine = reinterpret_cast<void*>(cb));
    return true;
}
namespace {
struct BonePose { float q[4], at[4], size[4]; };  // from the bone into the skeleton's space: size, turn, move
struct Mover { float in[12]; BonePose now; wound::Vec stand; float share; int side; };
bool boneNow(const Skel& s, int slot, BonePose* p) {
    return slot >= 0 && peek(s.buf + size_t(s.n + 1 + slot) * 48, p, sizeof *p) &&
           std::isfinite(p->q[0] + p->q[1] + p->q[2] + p->q[3] + p->at[0] + p->at[1] + p->at[2] + p->size[0] + p->size[1] + p->size[2]);
}
// Where a bone stands in the pose the meshes are made in, and the way into it from there: `binds` its skeleton data's (+0x30).
bool boneStands(uintptr_t binds, int i, Mover* m) {
    float a[16];
    if (!peek(binds + size_t(i) * 64, a, sizeof a)) return false;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 3; ++c) m->in[r * 3 + c] = a[r * 4 + c];
    const float* t = m->in + 9;  // (its axes are at right angles and of length 1: the way back is the way there turned over)
    m->stand = {-(t[0] * a[0] + t[1] * a[1] + t[2] * a[2]), -(t[0] * a[4] + t[1] * a[5] + t[2] * a[6]), -(t[0] * a[8] + t[1] * a[9] + t[2] * a[10])};
    return std::isfinite(m->stand.x + m->stand.y + m->stand.z);
}
// A side of the torso, as if it were round.
wound::Vec sideOf(float x, float y) { return wound::unit({x / 0.17f, y / 0.135f, 0}, {0, -1, 0}); }
// The bones that carry a torso's skin.
int skinMovers(const Skel& s, uintptr_t binds, Mover* all) {
    int have = 0;
    for (const SkinBone& k : kSkinBones) {
        Mover& m = all[have];
        const int b = boneIndex(s.obj, k.name);
        if (b < 0 || b >= int(s.n0) || !boneStands(binds, b, &m) || !boneNow(s, slotOf(s, b), &m.now)) continue;
        m.side = k.side, m.share = 1;
        ++have;
    }
    return have;
}
// How much each of them has to say on the side of `way`.
void shareOut(Mover* all, int have, wound::Vec way) {
    const wound::Vec mine = sideOf(way.x, way.y);
    for (int i = 0; i < have; ++i) {
        Mover& m = all[i];
        const float c = std::max(0.f, wound::dot(mine, m.side == 1 ? wound::Vec{0, -1, 0} : m.side == 2 ? wound::Vec{0, 1, 0} : sideOf(m.stand.x, m.stand.y - 0.02f)));
        m.share = c * c + 0.02f;
    }
}
// Where they take a place of the standing pose, in the skeleton's space: about how the skin is shared out (against pictures of five people: 1 to 3 cm off).
wound::Vec taken(const Mover* all, int have, wound::Vec p) {
    float sum[3] = {}, total = 0;
    for (int i = 0; i < have; ++i) {
        const Mover& m = all[i];
        const wound::Vec d = p - m.stand;
        const float apart = wound::dot(d, d) + 1e-4f, w = m.share / (apart * apart * apart);
        const float l[3] = {(p.x * m.in[0] + p.y * m.in[3] + p.z * m.in[6] + m.in[9]) * m.now.size[0], (p.x * m.in[1] + p.y * m.in[4] + p.z * m.in[7] + m.in[10]) * m.now.size[1],
                            (p.x * m.in[2] + p.y * m.in[5] + p.z * m.in[8] + m.in[11]) * m.now.size[2]};
        float o[3];
        qrot(m.now.q, l, o);
        for (int j = 0; j < 3; ++j) sum[j] += w * (o[j] + m.now.at[j]);
        total += w;
    }
    return {sum[0] / total, sum[1] / total, sum[2] / total};
}
constexpr int kSkinBoneCount = sizeof(kSkinBones) / sizeof(kSkinBones[0]);
bool skeletonOf(uint64_t ped, Skel* s, uintptr_t* binds) {
    uintptr_t sd = 0;
    return check() && g_poseWhy.empty() && openSkel(uintptr_t(ped), *s) && rd(s->obj + 0x18, sd) && rd(sd + 0x30, *binds) && *binds > 0x10000;
}
}  // namespace

bool bodySkin(uint64_t ped, int bone, wound::Vec way, const wound::Vec* stand, int n, wound::Vec* out) {
    Skel s;
    uintptr_t binds = 0;
    Mover all[kSkinBoneCount];
    BonePose home;
    if (!skeletonOf(ped, &s, &binds)) return false;
    const int have = skinMovers(s, binds, all);
    if (have < 12 || !boneNow(s, slotOf(s, bone), &home)) return false;
    shareOut(all, have, way);
    const float back[4] = {-home.q[0], -home.q[1], -home.q[2], home.q[3]};
    for (int k = 0; k < n; ++k) {
        const wound::Vec at = taken(all, have, stand[k]);
        const float o[3] = {at.x - home.at[0], at.y - home.at[1], at.z - home.at[2]};
        float l[3];
        qrot(back, o, l);
        if (!std::isfinite(l[0] + l[1] + l[2])) return false;
        out[k] = {l[0], l[1], l[2]};
    }
    return true;
}
namespace {
// The bones that the points of a model's part hang on: bytes of weight in its fields 16 and 17, four each, and which of the shape's own bones
// in 20 and 21; a stiff thing has no weights, and one bone for a point.
struct Hang { uintptr_t at[4] = {}; uint8_t size[4] = {}; };
bool hangs(const Hang& h, size_t k, bodyshape::Patch::Point* p) {
    int total = 0;
    for (int set = 0; set < 2; ++set) {
        uint8_t w[4] = {}, raw[16] = {};
        const uint8_t size = h.size[2 + set];
        if (size != 1 && size != 2 && size != 4 && size != 8 && size != 16) continue;
        if (!peek(h.at[2 + set] + k * size, raw, size)) return false;
        if (size <= 2) w[0] = 255;
        else if (h.size[set] != 4 || !peek(h.at[set] + k * 4, w, 4)) continue;
        for (int i = 0; i < 4; ++i) {
            if (!w[i]) continue;
            uint32_t b = 0;
            memcpy(&b, raw + (size <= 2 ? 0 : i * size / 4), size <= 2 ? size : size / 4);
            p->share[set * 4 + i] = w[i], p->bone[set * 4 + i] = uint16_t(b & 0xFFF), total += w[i];
        }
        if (size <= 2) break;
    }
    return total > 0;
}
// The points of a model near a place: of its finest shape (model +0x50), in the standing pose. A shape's parts have their points at
// +0x18 of a buffer, 8 bytes each: three numbers of 24, 24 and 16 bits; what they count from and by stands before them. `out`: those no
// more than 3 cm under `from` go there, with their bones, which a shape knows by the hashes of their names (+0x28).
void pointsNear(uintptr_t model, wound::Cover* c, std::vector<uint32_t>* raw, const Skel* s = nullptr, float from = 0, bodyshape::Patch* out = nullptr) {
    constexpr uint32_t kBuffer = 0x065F6FB0;  // its class
    float box[8];  // the least at 0, the most at 4; its heights are from the ground, a metre under the root the points are from
    if (!peek(model + 0x30, box, sizeof box)) return;
    const float high = c->at.z + 1.f;
    if (box[2] > high - 0.03f || box[6] < high + 0.03f || box[0] > c->at.x - 0.015f || box[4] < c->at.x + 0.015f) return;
    uintptr_t shape = 0, list = 0;
    for (int i = 0; i < 4 && !shape; ++i) rd(model + 0x50 + size_t(i) * 8, shape);
    uint16_t count = 0;
    if (!rd(shape, list) || !rd(shape + 8, count)) return;
    for (int i = 0; i < count && i < 64; ++i) {
        uintptr_t one = 0, parts = 0, names = 0;
        uint16_t n = 0, bones = 0;
        if (!rd(list + size_t(i) * 8, one) || !rd(one + 8, parts) || !rd(one + 0x10, n)) continue;
        rd(one + 0x14, bones), rd(one + 0x28, names);
        std::vector<int> known(out ? bones : 0, -2);  // the shape's bones: their places in out->bones, -1 the skeleton hasn't it, -2 not asked yet
        for (int j = 0; j < n && j < 64; ++j) {
            uintptr_t part = 0, buffer = 0, kind = 0, points = 0, fields = 0;
            uint32_t first = 0, many = 0;
            uint8_t size = 0, format = 0;
            if (!rd(parts + size_t(j) * 8, part) || !rd(part + 8, buffer) || !rd(buffer, kind) || kind != g_base + kBuffer || !rd(buffer + 0x18, points) || !rd(buffer + 0x40, fields)) continue;
            if (!rd(fields, first) || !rd(fields + 0xD0, size) || !rd(fields + 0x104, format) || !rd(fields + 0x138, many) || size != 8 || format != 16) continue;
            many >>= 10;
            float base[4], by[3];  // the fourth: which axis is which
            uint32_t order = 0;
            if (!many || many > 65536 || !peek(points + 0x60, base, sizeof base) || !peek(points + 0x70, by, sizeof by)) continue;
            raw->resize(size_t(many) * 2);
            if (!peek(points + first, raw->data(), size_t(many) * 8)) continue;
            memcpy(&order, base + 3, 4);
            Hang hang;
            for (int f = 0; out && f < 4; ++f) {
                static constexpr int kField[] = {16, 17, 20, 21};
                uint32_t at = 0;
                if (rd(fields + size_t(kField[f]) * 4, at) && rd(fields + 0xD0 + size_t(kField[f]), hang.size[f])) hang.at[f] = points + at;
            }
            for (size_t k = 0; k < many; ++k) {
                const uint32_t a = (*raw)[k * 2], b = (*raw)[k * 2 + 1];
                const float u = float(a >> 8) * by[0] + base[0], v = float((a & 0xFF) | (b & 0xFFFF) << 8) * by[1] + base[1], w = float(b >> 16) * by[2] + base[2];
                const wound::Vec at = order == 0 ? wound::Vec{w, v, u} : order == 1 ? wound::Vec{v, w, u} : wound::Vec{u, v, w};
                bodyshape::Patch::Point p;
                if (!c->add(at) || !out || c->off.back() < from - 0.03f || out->points.size() >= 400 || !hangs(hang, k, &p)) continue;
                p.at = at;
                int lost = 0;
                for (int q = 0; q < 8; ++q) {
                    if (!p.share[q]) continue;
                    const size_t own = p.bone[q];
                    if (own < known.size() && known[own] == -2) {
                        uint32_t name = 0;
                        const int bone = rd(names + own * 4, name) ? boneIndex(s->obj, name) : -1;
                        known[own] = bone < 0 || bone >= int(s->count) ? -1 : int(out->bones.size());
                        if (known[own] >= 0) out->bones.push_back(bone);
                    }
                    if (own < known.size() && known[own] >= 0) p.bone[q] = uint16_t(known[own]);
                    else lost += p.share[q], p.share[q] = 0;
                }
                if (lost < 128) out->points.push_back(p);
            }
        }
    }
}
// Seen from outside, at a place with this way into the body: to the right, and up.
void sides(wound::Vec in, wound::Vec* right, wound::Vec* up) {
    const wound::Vec o = in * -1.f;
    *up = wound::unit(wound::Vec{0, 0, 1} - o * o.z, {0, 1, 0}), *right = wound::cross(*up, o);
}
}  // namespace
bool bodyCover(uint64_t ped, wound::Vec* at, wound::Vec in, Patch* out) {
    metaped::Drawn things[96];
    *out = {};
    const int n = check() ? metaped::drawn(ped, things, 96) : 0;
    std::vector<uint32_t> raw;
    uint64_t best[4] = {};
    int models = 0;
    float high = -1;
    for (int i = 0; i < n; ++i) {
        if (!metaped::buildPart(things[i].category) && !metaped::garment(things[i].category)) continue;  // long hair lies over a back as well
        wound::Cover c(*at);
        uint64_t all[4];
        int have = 0;
        for (int f : {0, 2, 1})  // the middle one is what is seen from a few metres off; the finest isn't always there
            if ((have = gibs::models(things[i].files[f], all, 4)) > 0) break;
        for (int m = 0; m < have; ++m) pointsNear(uintptr_t(all[m]), &c, &raw);
        if (c.covers() && c.height() > high) high = c.height(), models = have, memcpy(best, all, sizeof best);
    }
    Skel s;
    uintptr_t binds = 0;
    if (!models || !skeletonOf(ped, &s, &binds)) return false;
    wound::Cover c(*at);
    for (int m = 0; m < models; ++m) pointsNear(uintptr_t(best[m]), &c, &raw, &s, high, out);
    wound::Plane plane;
    wound::Vec right, up, mid, r, u;
    sides(in, &right, &up);
    for (const Patch::Point& p : out->points) plane.add(wound::dot(p.at - *at, right), wound::dot(p.at - *at, up), p.at);
    if (out->points.size() < 6 || !plane.solve(&mid, &r, &u)) return *out = {}, false;
    *at = *at - in * std::min(0.1f, std::max(-0.06f, -wound::dot(mid - *at, in)));
    return true;
}
bool bodyPatch(uint64_t ped, int bone, const Patch& patch, wound::Vec at, wound::Vec in, wound::Vec out[3]) {
    using wound::Vec;
    Skel s;
    uintptr_t binds = 0, stands = 0;
    BonePose home;
    if (patch.points.size() < 6 || !skeletonOf(ped, &s, &binds) || !boneNow(s, slotOf(s, bone), &home)) return false;
    rd(s.obj + 0x1A0, stands);  // where the bones that clothes brought along stand
    struct By { Vec x, y, z, o; bool good = false; };
    std::vector<By> by(patch.bones.size());
    for (size_t i = 0; i < by.size(); ++i) {
        int b = patch.bones[i], slot = slotOf(s, b);
        for (int up = 0; slot < 0 && b >= 0 && up < 12; ++up) b = parentOf(s, b), slot = slotOf(s, b);  // one the game doesn't move goes with the one it's on
        Mover m;
        if (slot < 0 || !boneStands(b < int(s.n0) ? binds : stands, b < int(s.n0) ? b : b - int(s.n0), &m) || !boneNow(s, slot, &m.now)) continue;
        const auto through = [&m](float x, float y, float z, float w) {
            const float l[3] = {(x * m.in[0] + y * m.in[3] + z * m.in[6] + w * m.in[9]) * m.now.size[0], (x * m.in[1] + y * m.in[4] + z * m.in[7] + w * m.in[10]) * m.now.size[1],
                                (x * m.in[2] + y * m.in[5] + z * m.in[8] + w * m.in[11]) * m.now.size[2]};
            float o[3];
            qrot(m.now.q, l, o);
            return Vec{o[0] + w * m.now.at[0], o[1] + w * m.now.at[1], o[2] + w * m.now.at[2]};
        };
        by[i] = {through(1, 0, 0, 0), through(0, 1, 0, 0), through(0, 0, 1, 0), through(0, 0, 0, 1), true};
    }
    Vec right, up;
    sides(in, &right, &up);
    wound::Plane plane;
    int n = 0;
    for (const Patch::Point& p : patch.points) {
        Vec sum;
        float total = 0;
        for (int q = 0; q < 8; ++q) {
            if (!p.share[q] || p.bone[q] >= by.size() || !by[p.bone[q]].good) continue;
            const By& b = by[p.bone[q]];
            sum = sum + (b.x * p.at.x + b.y * p.at.y + b.z * p.at.z + b.o) * float(p.share[q]), total += p.share[q];
        }
        if (total < 128) continue;
        plane.add(wound::dot(p.at - at, right), wound::dot(p.at - at, up), sum * (1 / total) - Vec{home.at[0], home.at[1], home.at[2]}), ++n;
    }
    Vec now[3];
    if (n < 6 || !plane.solve(now, now + 1, now + 2)) return false;
    const float back[4] = {-home.q[0], -home.q[1], -home.q[2], home.q[3]};
    for (int i = 0; i < 3; ++i) {
        const float o[3] = {now[i].x, now[i].y, now[i].z};
        float l[3];
        qrot(back, o, l);
        out[i] = {l[0], l[1], l[2]};
    }
    return wound::length(out[1]) > 0.3f && wound::length(out[2]) > 0.3f && wound::length(out[0]) < 1.f;
}
#else
bool recordHook(void (*)(uintptr_t, uintptr_t)) { return false; }
bool placeNow(uint64_t, float*) { return false; }
bool held(uint64_t, Held*) { return false; }
wound::Vec heldAt(const Held&, const char*, bool*) { return {}; }
wound::Vec heldWay(const Held&, const char*, wound::Vec stand) { return stand; }
bool onlyLimb(uint64_t, const char*, const Held&, const char*, const char*, bool) { return false; }
int bodyRods(uint64_t, uint64_t, bool, wound::Rod*, int) { return 0; }
bool limbShift(uint64_t, float*, float*) { return false; }
bool holdsCopies() { return false; }
bool limbBone(uint64_t, const char*, const char*, int*, wound::Vec*, LimbNow*) { return false; }
void noneOfIt(uint64_t) {}
void allOfIt(uint64_t) {}
void limbPose(uintptr_t) {}
bool sizeOf(uint64_t, float) { return false; }
bool bodyCover(uint64_t, wound::Vec*, wound::Vec, Patch*) { return false; }
bool bodyPatch(uint64_t, int, const Patch&, wound::Vec, wound::Vec, wound::Vec*) { return false; }
bool bodyPlace(uint64_t, const float[3], BodyPlace*) { return false; }
bool bodySkin(uint64_t, int, wound::Vec, const wound::Vec*, int, wound::Vec*) { return false; }
#endif

// ============================================================================================
//  The menu: Wardrobe > Body Shape
// ============================================================================================
namespace {
void refreshWho() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (check()) g_who = playedWho();
#else
    g_who = g_simOn ? g_simWho : -1;
#endif
}
std::string status() {
    std::string why;
    if (!supported(&why)) return why;
    refreshWho();
    if (g_who < 0) return "Only on Jason or Lucia";
    return whoName(g_who);
}
bool usable(std::string* why) {
    if (!supported(why)) return false;
    refreshWho();
    if (g_who < 0) {
        if (why) *why = "Body Shape works on Jason and Lucia: go back to your story character (Model Changer > Restore Original Character).";
        return false;
    }
    return true;
}
// A page that can't shape anything says why, and nothing else.
bool header(ui::Menu& m) {
    std::string why;
    if (usable(&why)) return true;
    m.info("Not Available", why, [why] { return i18n::tr(why); });
    return false;
}
float avgOf(const Shape& s, int kind) {
    float sum = 0;
    int n = 0;
    for (int i = 0; i < NC; ++i)
        if (kControls[i].kind == kind) sum += s.body[i], ++n;
    return n ? sum / n : 0.f;
}
void setAll(Shape& s, int kind, float v) {
    for (int i = 0; i < NC; ++i)
        if (kControls[i].kind == kind) s.body[i] = v;
}
// The body controls the character's body has (a man's body has no breast controls, say).
std::set<uint32_t> presentControls() {
    std::set<uint32_t> out;
#if defined(_WIN32) && defined(_MSC_VER)
    if (!check() || g_coreFault.load()) return out;
    if (const uintptr_t store = storeOf(uintptr_t(pedObject()))) {
        dofsOf(store, g_dofs);
        for (const Dof& d : g_dofs) out.insert(d.id);
    }
#endif
    return out;
}
float rnd(float lo, float hi) { return lo + (hi - lo) * float(rand() % 10001) / 10000.f; }
float snap(float v, float step) { return std::round(v / step) * step; }

void randomBody(Shape& s) {
    const float fat = rnd(-45.f, 70.f), mus = rnd(-10.f, 60.f);
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        if (c.kind == 1) s.body[i] = snap(fat + rnd(-15.f, 15.f), 5.f);
        else if (c.kind == 2) s.body[i] = snap(mus + rnd(-12.f, 12.f), 5.f);
        else s.body[i] = snap(c.less ? rnd(-40.f, 45.f) : rnd(-15.f, 50.f), 5.f);
    }
}
void randomFace(Shape& s) {
    for (int i = 0; i < NF; ++i) s.face[i] = kFace[i].random ? snap(rnd(-60.f, 60.f), 5.f) : 0.f;
}

void groupPage(ui::Menu& m, int g) {
    if (!header(m)) return;
    Shape& s = cur();
    const std::set<uint32_t> have = presentControls();  // empty: not known (no game, loading): every row shows
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        if (c.group != g || (!have.empty() && !have.count(c.more))) continue;
        const bool pair = c.less != 0;
        std::string desc = c.kind == 1 ? "More (right) or less (left) fat here than the character has. Body Fat "
                                         "moves this with the rest."
                         : c.kind == 2 ? "Muscle here: right is more. Body Muscle moves it with the rest."
                         : pair ? "Right is more, left is less than the character's own."
                                : "Right is more than the character's own.";
        m.real(c.label, &s.body[i], pair ? -100.f : -50.f, 150.f, 5.f, "%+.0f%%", desc, [] { g_bodyDirty = true; touch(); }).exp();
    }
    m.action("Reset This Page", "Every slider on this page back to the character's own.", [g] {
        Shape& s = cur();
        for (int i = 0; i < NC; ++i)
            if (kControls[i].group == g) s.body[i] = 0;
        g_bodyDirty = true;
        touch();
        ui::refresh();
    });
}

void facePage(ui::Menu& m, int sect) {
    if (!header(m)) return;
    Shape& s = cur();
    for (int i = 0; i < NF; ++i) {
        if (kFace[i].section != sect) continue;
        m.real(kFace[i].label, &s.face[i], -100.f, 100.f, 5.f, "%+.0f%%", "Right is more, left is less. 0 is the character's own.",
               [] { g_faceDirty = true; touch(); }).exp();
    }
}
}  // namespace

int buildMenu() {
    load();
    const int firstPage = ui::menuCount();  // every page made here keeps its values in bodyshape.ini, not Remember Options
    g_root = ui::create("Body Shape", "body_shape");
    for (int g = 0; g < G_COUNT; ++g) {
        g_groupMenu[g] = ui::create(kGroupName[g]);
        ui::get(g_groupMenu[g]).rebuild = [g](ui::Menu& m) { groupPage(m, g); };
    }
    g_faceMenu = ui::create("Face Shape");
    for (int f = 0; f < S_COUNT; ++f) {
        g_faceSect[f] = ui::create(kFaceSection[f]);
        ui::get(g_faceSect[f]).rebuild = [f](ui::Menu& m) { facePage(m, f); };
    }
    ui::get(g_faceMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        static const char* const desc[S_COUNT] = {"Head width, height and depth, the back of the head.", "Jaw and chin: size, width, forward, height.",
                                                  "Cheek fullness, out, height.", "Eye size, spacing, height and depth; iris and pupil size.",
                                                  "Ear size, out, height; earlobes, ear tips.", "Teeth size, throat, neck sides."};
        for (int f = 0; f < S_COUNT; ++f) m.link(kFaceSection[f], g_faceSect[f], desc[f]);
        m.action("Random Face", "A random face shape (again for another one).", [] { randomFace(cur()); g_faceDirty = true; touch(); ui::refresh(); }).exp();
        m.action("Reset Face", "Every face slider back to the character's own.", [] {
            for (float& v : cur().face) v = 0;
            g_faceDirty = true;
            touch();
            ui::refresh();
        });
    };
    g_fitMenu = ui::create("Clothes Fit");
    ui::get(g_fitMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        Shape& s = cur();
        for (int i = 0; i < NFIT; ++i)
            m.real(kFit[i].label, &s.fit[i], kFit[i].lo, kFitHi, 0.5f, "%+.1f cm", kFit[i].desc, [] { g_fitDirty = true; touch(); }).exp();
        m.action("Reset Clothes Fit", "Everything back to the game's own fit.", [] {
            for (float& v : cur().fit) v = 0;
            g_fitDirty = true;
            touch();
            ui::refresh();
        });
    };
    g_bounceMenu = ui::create("Bounce");
    ui::get(g_bounceMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        Shape& s = cur();
        for (int i = 0; i < 4; ++i)
            m.real(kBounce[i].label, &s.bounce[i], 0.f, kBounce[i].hi, i < 2 ? 10.f : 5.f, "%.0f%%", kBounce[i].desc, [] { g_bounceDirty = true; touch(); }).exp();
        m.action("Bounce Off", "Back to the game's own motion.", [] {
            Shape& s = cur();
            for (int i = 0; i < 4; ++i) s.bounce[i] = kBounce[i].def;
            g_bounceDirty = true;
            touch();
            ui::refresh();
        });
    };
    ui::get(g_root).rebuild = [](ui::Menu& m) {
        m.info("Character", "Body Shape works on the story character you play. Jason and Lucia keep separate "
                            "settings, put back every time you play them.", [] { return i18n::tr(status()); });
        if (!header(m)) return;
        Shape& s = cur();
        g_macro[0] = avgOf(s, 1);
        g_macro[1] = avgOf(s, 2);
        m.real("Body Fat", &g_macro[0], -100.f, 120.f, 5.f, "%+.0f%%", "More (right) or less (left) fat everywhere "
                                                                       "at once. The pages below fine-tune each "
                                                                       "part.",
               [] { setAll(cur(), 1, g_macro[0]); g_bodyDirty = true; touch(); }).exp();
        m.real("Body Muscle", &g_macro[1], -40.f, 120.f, 5.f, "%+.0f%%", "Muscle on every body part at once. The pages below fine-tune each part.",
               [] { setAll(cur(), 2, g_macro[1]); g_bodyDirty = true; touch(); }).exp();
        const float own = s.own > 0 ? s.own : 1.f;
        const float maxPct = std::floor(kMaxSize / own * 100.f);
        m.real("Body Size", &s.size, 100.f, maxPct, 1.f, "%.0f%%", "The whole body bigger, as a share of the "
                                                                   "character's own size (100%). It never goes "
                                                                   "smaller.",
               [] { g_bodyDirty = true; touch(); }).exp();
        m.toggle("Stand Straight When Taller", &s.stand, "A taller body stands on bent knees in this game. This "
                 "raises the hips and straightens the legs so the feet stay on the ground.", [] { g_bodyDirty = true; touch(); }).exp();
        for (int g = 0; g < G_COUNT; ++g) m.link(kGroupName[g], g_groupMenu[g], kGroupDesc[g]);
        m.link("Face Shape", g_faceMenu, "Head, jaw, chin, cheeks, eyes, ears, teeth and neck.");
        m.link("Clothes Fit", g_fitMenu, "Clothes further from the body or closer, in centimetres; shoulder width and arm length.");
        m.link("Bounce", g_bounceMenu, "Breast and butt bounce, softness and settling.");
        m.action("Random Body", "A random body: fat, muscle and shape (again for another one).", [] {
            randomBody(cur());
            g_bodyDirty = true;
            touch();
            ui::refresh();
        }).exp();
        m.action("Reset Body", "Every body slider and the size back to the character's own (face, fit and bounce stay).", [] {
            Shape& s = cur();
            for (float& v : s.body) v = 0;
            s.size = 100.f;
            g_bodyDirty = true;
            touch();
            ui::refresh();
        });
        m.action("Reset Everything", "Body, size, face, clothes fit and bounce all back to the character's own.", [] {
            Shape& s = cur();
            const auto base = s.base;
            const float own = s.own;
            s = Shape{};
            s.base = base, s.own = own;
            g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = true;
            touch();
            ui::refresh();
            util::notify("Body Shape: %s's own body is back", i18n::tr(whoName(g_who)).c_str());
        });
    };
    for (int id = firstPage; id < ui::menuCount(); ++id) ui::get(id).remember = false;
    return g_root;
}

// Reset Kerosene (0.12.0, #101): both characters' body, size, face, fit and bounce back to their own, saved at once.
void resetAll() {
    for (Shape& s : g_s) {
        const auto base = s.base;
        const float own = s.own;
        s = Shape{};
        s.base = base, s.own = own;
    }
    g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = true;
    g_dirtySave = true;
    g_saveAt = util::now();
}

bool writeCode(uintptr_t at, const uint8_t* bytes, size_t n) {
    int r = -2;
    for (int tries = 0; tries < 20 && r == -2; ++tries) r = patchCode(at, bytes, n, n);
    return r >= 0;
}
}  // namespace bodyshape
