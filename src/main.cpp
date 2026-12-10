// NV Reactive Ragdoll : reactions physiques des PNJ vivants aux coups (plugin xNVSE, Fallout New Vegas 1.4.0.525).
// Licence GPL-3.0 (offsets repris de JIP LN NVSE, GPL-3). Voir docs/00-conception.md.
//
// Etape 0 : le plugin se charge, ecrit son journal, lit son .ini, ecoute deux touches.
// Etape 1 : F8 liste les corps physiques du PNJ vise (os, masse, anime ou dynamique).
// Etape 2 : un coup pousse le corps touche et ses voisins (impulsion au point d'impact). F7 pousse le PNJ vise.
//           Le moteur ne pousse que des corps dynamiques : sur un vivant, c'est le « Ragdoll Feedback » natif
//           (section [RagdollAnim] du jeu) qui doit les rendre dynamiques. Le plugin l'active et journalise ce qu'il voit.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdlib>
#include <share.h>
#include <initializer_list>
#include "game.h"

namespace
{
	constexpr UInt32 kPluginVersion = 35;            // pour xNVSE : entier qui augmente a chaque version publiee
	constexpr const char* kVersionName = "0.35.0-alpha"; // pour les joueurs : version du paquet
	constexpr const char* kPluginName = "NVReactiveRagdoll";

	PluginHandle g_handle = 0xFFFFFFFF;
	NVSEMessagingInterface* g_messaging = nullptr;
	NVSEEventManagerInterface* g_events = nullptr;
	char g_gameDir[MAX_PATH] = {};
	char g_iniPath[MAX_PATH] = {};
	FILE* g_log = nullptr;
	bool g_explosionReactions = false; // le mod Explosion Reactions est actif (etape 8)
	float g_humanMass = 0.f;           // masse totale d'un squelette humain, mesuree au premier coup (etape 7)

	// ------------------------------------------------------------------ journal
	void Log(const char* fmt, ...)
	{
		if (!g_log) return;
		SYSTEMTIME t;
		GetLocalTime(&t);
		fprintf(g_log, "%02u:%02u:%02u.%03u ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
		va_list args;
		va_start(args, fmt);
		vfprintf(g_log, fmt, args);
		va_end(args);
		fputc('\n', g_log);
		fflush(g_log);
	}

	// ------------------------------------------------------------------ reglages (.ini du plugin)
	struct Config
	{
		bool enabled = true;
		bool nativeFeedback = false; // activation native du feedback, experimental
		bool recoveryAssist = false; // preparation physique du relever vanilla
		bool livingBalance = false;  // experimental : seulement un ragdoll deja dynamique
		bool livingReactions = false; // 0 : les vivants restent ceux du jeu de base, tout se joue a la mort
		bool verbose = true;
		bool performanceLog = false;
		int maxActiveRagdolls = 8;
		bool reactPlayer = false;
		int keyDump = VK_F8;
		int keyPush = VK_F7;
		float testPush = 150.f;
		// [Hits] impulsions en unites Havok (masse x unites Havok/s)
		float basePush = 20.f;
		float pushPerDamage = 1.5f;
		float maxPush = 120.f;
		float meleeMult = 1.5f;
		float explosionMult = 2.0f;
		float criticalMult = 1.3f;
		float neighbourShare = 0.4f;
		float up = 0.1f;
		// [Death] coup fatal : poussee gardee jusqu'au passage en ragdoll de mort
		bool deferFatal = true;
		float fatalWait = 1.0f;
		float fatalMult = 1.5f; // morts exagerees : la balle qui tue pousse fort
		float carryVelocity = 1.0f; // part de la vitesse de course gardee en tombant (mort ou renverse)
		// [Reactions] charge des coups : chaque coup ajoute sa force, la charge retombe avec le temps
		bool stagger = true;
		bool knockdown = true;
		float staggerAt = 60.f;
		float knockAt = 140.f;
		float stressHalfLife = 0.4f;
		float staggerCooldown = 1.5f;
		float knockForce = 30.f;
		float knockForceMax = 2.0f;
		float knockLocalShare = 0.5f;
		// [Muscles] etape 4
		bool muscles = true;
		bool musclesOnKnockdown = true;
		bool musclesOnDeath = true;
		float muscleTime = 1.5f;
		float muscleDeathTime = 1.5f; // duree maximale de la chute (ecourtee des qu'il est au sol)
		float jointDamping = 0.25f;
		float neckDamping = 0.5f;
		float armPull = 25.f;
		float armDamping = 8.f;
		float armMaxDv = 4.f;
		// [Death] etape 5 : facon de mourir
		bool grab = true;
		float grabChance = 0.7f;
		float grabPull = 1.5f;
		bool headshotLimp = false;
		bool adaptiveDeaths = true; // variations selon choc, zone et etat du corps
		// [Balance] agonie debout facon Euphoria : il cherche son equilibre, fait des pas, encaisse, puis lache
		bool balance = true;
		float balanceTimeMin = 1.5f;
		float balanceTimeMax = 3.5f;
		float balanceMaxDamage = 400.f;
		float balanceSupport = 0.6f;  // creatures seulement : part du poids portee (elles n'ont pas le modele de jambes)
		float balancePushMult = 0.6f;
		float sway = 0.2f;
		float balanceArms = 0.6f;
		float hitVitalityLoss = 0.35f;
		// Equilibre des humains. Tout est sans unite : les longueurs en hauteur de bassin (h0), les temps en
		// T0 = racine(h0 / gravite), le temps de chute naturel du corps. Les reglages valent donc quelle que soit
		// l'echelle du moteur physique.
		bool havokClock = false; // echantillonnage du temps PSI, aucun hook
		bool gripEnvironment = false; // ressort d'accroche limite, avec contact
		bool creatureSupport = false; // appuis des creatures confirmes par contacts
		bool braceEnvironment = false; // experimental : mains vers une surface accessible
		bool terrainAware = false;  // experimental : contacts Havok et raycasts, a valider en jeu
		float legStiffness = 16.f;    // ressort des jambes (x gravite / h0)
		float legDamping = 8.f;       // son amortissement (critique = 2 racine(raideur))
		float legMaxForce = 2.5f;     // force maximale des jambes, en poids du corps
		float sag = 0.4f;             // part de sa hauteur perdue quand ses forces s'en vont (genoux qui plient)
		float friction = 0.35f;       // il se retient au plus avec cette force (x poids) ; au-dela il doit faire un pas
		float holdGain = 2.f;         // rappel du corps au-dessus de ses appuis
		float holdDamping = 1.5f;
		float uprightGain = 2.f;      // rappel du tronc vers la verticale (x 1/T0)
		float stepTime = 1.1f;        // duree d'un pas (x T0)
		float stepLead = 1.0f;        // anticipation du point de capture (x T0 ; 1 = pendule inverse)
		float stepLift = 0.12f;       // hauteur du pas (x h0)
		float stepZone = 0.12f;       // rayon de la zone d'appui autour des pieds (x h0)
		float maxTilt = 60.f;         // degres : au-dela il a perdu l'equilibre
		float minHeight = 0.45f;      // bassin plus bas que ca (x h0) : ses jambes ont lache
		float headLook = 1.f;         // il regarde celui qui lui tire dessus
		float woundedLimb = 0.3f;     // force qui reste a un membre touche
		float flinchTime = 0.25f;     // une balle dans le tronc : le dos se plie pendant ... s
		// [Balance] muscles d'articulation vers la pose debout photographiee a la mort
		bool pose = true;
		float poseStrength = 30.f;
		float poseDamping = 6.f;
		float poseMaxDv = 8.f;
		float legStrength = 1.5f;
		float spineStrength = 1.0f;
		float armStrength = 0.3f;
		float neckStrength = 0.6f;
		float stepLegRelax = 0.3f;
		float fallPose = 0.25f;
		bool writhe = true;
		float writheChance = 0.6f;
		float writheTime = 3.f;
		float writheTimer = 0.7f;
		float writheStrength = 0.35f;
		float writhePull = 0.5f;
		float writheMaxDamage = 400.f;
		// etape 6 : [Fire], [Shock], [Explosions]
		bool elements = true;
		float burnTime = 2.5f;
		float burnDeathTime = 2.5f;
		float flailTimer = 0.3f;
		float fireArmPull = 1.2f;
		float fireLegKick = 6.f;
		float livingFlail = 15.f;
		float shockTime = 1.5f;
		float shockShake = 1.5f;
		float livingShake = 8.f;
		float explosionUp = 0.5f;
		float explosionKnockMult = 1.5f;
		float flyTime = 1.2f;
		float flyMinSpeed = 3.f;
		float windmillSpeed = 8.f;
		// [Compatibility] etape 8
		bool yieldExplosionReactions = true;
		// [Creatures] etape 7
		bool creatures = true;
		bool creatureStagger = true;
		bool creatureKnockdown = true;
		bool creatureMuscles = true;
		bool massScaling = true;
		float creatureThreshold = 1.0f;
		// [RagdollAnim] reglages natifs du jeu
		bool forceFeedback = true;
	} g_cfg;

	// Un INI edite a la main ne doit jamais introduire NaN ou Inf dans les corps Havok.
	float ParseFiniteNumber(const char* text,float def)
	{
		char* end=nullptr; float x=strtof(text,&end);
		if(end==text || !std::isfinite(x) || fabsf(x)>100000.f) return def;
		while(*end==' ' || *end=='\t' || *end=='\r' || *end=='\n') ++end;
		return *end ? def : x;
	}
	float IniFloat(const char* sec, const char* key, float def)
	{
		char buf[64];
		GetPrivateProfileStringA(sec, key, "", buf, sizeof(buf), g_iniPath);
		return buf[0] ? ParseFiniteNumber(buf,def) : def;
	}
	int IniInt(const char* sec, const char* key, int def) { return (int)GetPrivateProfileIntA(sec, key, def, g_iniPath); }

	// Relecture a chaud : le menu MCM enregistre le .ini quand on ferme le menu pause ; on regarde sa date
	// d'ecriture une fois par seconde.
	FILETIME g_iniTime = {};
	DWORD g_lastIniCheck = 0;

	bool IniWriteTime(FILETIME& out)
	{
		WIN32_FILE_ATTRIBUTE_DATA d;
		if (!GetFileAttributesExA(g_iniPath, GetFileExInfoStandard, &d)) return false;
		out = d.ftLastWriteTime;
		return true;
	}

	void LoadConfig()
	{
		Config c;
		c.enabled = IniInt("General", "bEnabled", 1) != 0;
		c.verbose = IniInt("General", "bVerbose", 1) != 0;
		c.performanceLog = IniInt("General","bPerformanceLog",0)!=0;
		c.maxActiveRagdolls = IniInt("General","iMaxActiveRagdolls",8);
		if(c.maxActiveRagdolls<1) c.maxActiveRagdolls=1;
		if(c.maxActiveRagdolls>24) c.maxActiveRagdolls=24;
		c.reactPlayer = IniInt("General", "bReactPlayer", 0) != 0;
		c.keyDump = IniInt("Debug", "iDumpKey", VK_F8);
		c.keyPush = IniInt("Debug", "iPushKey", VK_F7);
		c.testPush = IniFloat("Debug", "fTestPush", c.testPush);
		c.basePush = IniFloat("Hits", "fBasePush", c.basePush);
		c.pushPerDamage = IniFloat("Hits", "fPushPerDamage", c.pushPerDamage);
		c.maxPush = IniFloat("Hits", "fMaxPush", c.maxPush);
		c.meleeMult = IniFloat("Hits", "fMeleeMult", c.meleeMult);
		c.explosionMult = IniFloat("Hits", "fExplosionMult", c.explosionMult);
		c.criticalMult = IniFloat("Hits", "fCriticalMult", c.criticalMult);
		c.neighbourShare = IniFloat("Hits", "fNeighbourShare", c.neighbourShare);
		c.up = IniFloat("Hits", "fUp", c.up);
		c.deferFatal = IniInt("Death", "bDeferFatalPush", 1) != 0;
		c.fatalWait = IniFloat("Death", "fWaitTime", c.fatalWait);
		c.fatalMult = IniFloat("Death", "fPushMult", c.fatalMult);
		c.carryVelocity = IniFloat("Death", "fCarryVelocity", c.carryVelocity);
		c.stagger = IniInt("Reactions", "bStagger", 1) != 0;
		c.knockdown = IniInt("Reactions", "bKnockdown", 1) != 0;
		c.staggerAt = IniFloat("Reactions", "fStaggerAt", c.staggerAt);
		c.knockAt = IniFloat("Reactions", "fKnockdownAt", c.knockAt);
		c.stressHalfLife = IniFloat("Reactions", "fChargeHalfLife", c.stressHalfLife);
		c.staggerCooldown = IniFloat("Reactions", "fStaggerCooldown", c.staggerCooldown);
		c.knockForce = IniFloat("Reactions", "fKnockdownForce", c.knockForce);
		c.knockForceMax = IniFloat("Reactions", "fKnockdownForceMaxMult", c.knockForceMax);
		c.knockLocalShare = IniFloat("Reactions", "fKnockdownLocalPush", c.knockLocalShare);
		c.muscles = IniInt("Muscles", "bEnabled", 1) != 0;
		c.musclesOnKnockdown = IniInt("Muscles", "bOnKnockdown", 1) != 0;
		c.musclesOnDeath = IniInt("Muscles", "bOnDeath", 1) != 0;
		c.muscleTime = IniFloat("Muscles", "fKnockdownTime", c.muscleTime);
		c.muscleDeathTime = IniFloat("Muscles", "fDeathTime", c.muscleDeathTime);
		c.jointDamping = IniFloat("Muscles", "fJointTension", c.jointDamping);
		c.neckDamping = IniFloat("Muscles", "fNeckTension", c.neckDamping);
		c.armPull = IniFloat("Muscles", "fArmPull", c.armPull);
		c.armDamping = IniFloat("Muscles", "fArmDamping", c.armDamping);
		c.armMaxDv = IniFloat("Muscles", "fArmMaxSpeed", c.armMaxDv);
		c.grab = IniInt("Death", "bGrabWound", 1) != 0;
		c.grabChance = IniFloat("Death", "fGrabChance", c.grabChance);
		c.grabPull = IniFloat("Death", "fGrabPull", c.grabPull);
		c.livingReactions = IniInt("General", "bLivingReactions", 0) != 0;
		c.livingBalance = IniInt("General", "bLivingBalance", 0) != 0;
		c.nativeFeedback = IniInt("General", "bNativeFeedback", 0) != 0;
		c.recoveryAssist = IniInt("General", "bRecoveryAssist", 0) != 0;
		c.havokClock = IniInt("Stand", "bHavokClock", 0) != 0;
		c.gripEnvironment = IniInt("Stand", "bGripEnvironment", 0) != 0;
		c.creatureSupport = IniInt("Creatures", "bContactSupport", 0) != 0;
		c.braceEnvironment = IniInt("Stand", "bBraceEnvironment", 0) != 0;
		c.headshotLimp = IniInt("Death", "bHeadshotLimp", 0) != 0;
		c.adaptiveDeaths = IniInt("Death","bAdaptiveDeaths",1)!=0;
		c.balance = IniInt("Balance", "bEnabled", 1) != 0;
		c.balanceTimeMin = IniFloat("Balance", "fTimeMin", c.balanceTimeMin);
		c.balanceTimeMax = IniFloat("Balance", "fTimeMax", c.balanceTimeMax);
		c.balanceMaxDamage = IniFloat("Balance", "fMaxDamage", c.balanceMaxDamage);
		c.balanceSupport = IniFloat("Balance", "fSupport", c.balanceSupport);
		c.balancePushMult = IniFloat("Balance", "fPushMult", c.balancePushMult);
		c.sway = IniFloat("Balance", "fSway", c.sway);
		c.balanceArms = IniFloat("Balance", "fArms", c.balanceArms);
		c.hitVitalityLoss = IniFloat("Balance", "fHitWeaken", c.hitVitalityLoss);
		c.woundedLimb = IniFloat("Balance", "fWoundedLimb", c.woundedLimb);
		c.flinchTime = IniFloat("Balance", "fFlinchTime", c.flinchTime);
		c.headLook = IniFloat("Balance", "fHeadLook", c.headLook);
		// [Stand] : nouvelles cles (0.8), sans unite ; les anciennes cles de pas de [Balance] ne sont plus lues
		c.terrainAware = IniInt("Stand", "bTerrainAware", 0) != 0;
		c.legStiffness = IniFloat("Stand", "fLegStiffness", c.legStiffness);
		c.legDamping = IniFloat("Stand", "fLegDamping", c.legDamping);
		c.legMaxForce = IniFloat("Stand", "fLegMaxForce", c.legMaxForce);
		c.sag = IniFloat("Stand", "fSag", c.sag);
		c.friction = IniFloat("Stand", "fGrip", c.friction);
		c.holdGain = IniFloat("Stand", "fHoldGain", c.holdGain);
		c.holdDamping = IniFloat("Stand", "fHoldDamping", c.holdDamping);
		c.uprightGain = IniFloat("Stand", "fUpright", c.uprightGain);
		c.stepTime = IniFloat("Stand", "fStepTime", c.stepTime);
		c.stepLead = IniFloat("Stand", "fStepLead", c.stepLead);
		c.stepLift = IniFloat("Stand", "fStepLift", c.stepLift);
		c.stepZone = IniFloat("Stand", "fStepZone", c.stepZone);
		c.maxTilt = IniFloat("Stand", "fMaxTilt", c.maxTilt);
		c.minHeight = IniFloat("Stand", "fMinHeight", c.minHeight);
		c.pose = IniInt("Balance", "bJointMuscles", 1) != 0;
		c.poseStrength = IniFloat("Balance", "fJointStrength", c.poseStrength);
		c.poseDamping = IniFloat("Balance", "fJointDamping", c.poseDamping);
		c.poseMaxDv = IniFloat("Balance", "fJointMaxSpeed", c.poseMaxDv);
		c.legStrength = IniFloat("Balance", "fLegStrength", c.legStrength);
		c.spineStrength = IniFloat("Balance", "fSpineStrength", c.spineStrength);
		c.armStrength = IniFloat("Balance", "fArmStrength", c.armStrength);
		c.neckStrength = IniFloat("Balance", "fNeckStrength", c.neckStrength);
		c.stepLegRelax = IniFloat("Balance", "fStepLegRelax", c.stepLegRelax);
		c.fallPose = IniFloat("Balance", "fFallPose", c.fallPose);
		c.writhe = IniInt("Death", "bWrithe", 1) != 0;
		c.writheChance = IniFloat("Death", "fWritheChance", c.writheChance);
		c.writheTime = IniFloat("Death", "fWritheTime", c.writheTime);
		c.writheTimer = IniFloat("Death", "fWritheTimer", c.writheTimer);
		c.writheStrength = IniFloat("Death", "fWritheStrength", c.writheStrength);
		c.writhePull = IniFloat("Death", "fWrithePull", c.writhePull);
		c.writheMaxDamage = IniFloat("Death", "fWritheMaxDamage", c.writheMaxDamage);
		c.elements = IniInt("General", "bElements", 1) != 0;
		c.burnTime = IniFloat("Fire", "fBurnTime", c.burnTime);
		c.burnDeathTime = IniFloat("Fire", "fDeathTime", c.burnDeathTime);
		c.flailTimer = IniFloat("Fire", "fFlailTimer", c.flailTimer);
		c.fireArmPull = IniFloat("Fire", "fArmPull", c.fireArmPull);
		c.fireLegKick = IniFloat("Fire", "fLegKick", c.fireLegKick);
		c.livingFlail = IniFloat("Fire", "fLivingFlail", c.livingFlail);
		c.shockTime = IniFloat("Shock", "fShockTime", c.shockTime);
		c.shockShake = IniFloat("Shock", "fShake", c.shockShake);
		c.livingShake = IniFloat("Shock", "fLivingShake", c.livingShake);
		c.explosionUp = IniFloat("Explosions", "fUp", c.explosionUp);
		c.explosionKnockMult = IniFloat("Explosions", "fKnockdownMult", c.explosionKnockMult);
		c.flyTime = IniFloat("Explosions", "fFlyTime", c.flyTime);
		c.flyMinSpeed = IniFloat("Explosions", "fFlyMinSpeed", c.flyMinSpeed);
		c.windmillSpeed = IniFloat("Explosions", "fWindmillSpeed", c.windmillSpeed);
		c.yieldExplosionReactions = IniInt("Compatibility", "bYieldToExplosionReactions", 1) != 0;
		c.creatures = IniInt("Creatures", "bEnabled", 1) != 0;
		c.creatureStagger = IniInt("Creatures", "bStagger", 1) != 0;
		c.creatureKnockdown = IniInt("Creatures", "bKnockdown", 1) != 0;
		c.creatureMuscles = IniInt("Creatures", "bMuscles", 1) != 0;
		c.massScaling = IniInt("Creatures", "bMassScaling", 1) != 0;
		c.creatureThreshold = IniFloat("Creatures", "fThresholdMult", c.creatureThreshold);
		c.forceFeedback = IniInt("RagdollAnim", "bRagdollFeedback", 1) != 0;
		if(c.balanceTimeMin<0.f) c.balanceTimeMin=0.f;
		if(c.balanceTimeMax<c.balanceTimeMin) c.balanceTimeMax=c.balanceTimeMin;
		if(c.knockAt<0.f) c.knockAt=0.f;
		if(c.staggerAt<0.f) c.staggerAt=0.f;
		if(c.maxPush<0.f) c.maxPush=0.f;
		if(c.poseMaxDv<0.f) c.poseMaxDv=0.f;
		if(c.armMaxDv<0.f) c.armMaxDv=0.f;
		if(c.jointDamping<0.f) c.jointDamping=0.f;
		if(c.neckDamping<0.f) c.neckDamping=0.f;
		if(c.woundedLimb<0.f) c.woundedLimb=0.f;
		if(c.woundedLimb>1.f) c.woundedLimb=1.f;
		g_cfg = c;
		IniWriteTime(g_iniTime);
		Log("Reglages lus : %s (%s)", g_iniPath,
			GetFileAttributesA(g_iniPath) != INVALID_FILE_ATTRIBUTES ? "trouve" : "ABSENT, valeurs par defaut");
		Log("  actif %d, poussee %.1f + %.2f/degat (max %.0f), voisins %.2f, test F7 %.0f",
			c.enabled, c.basePush, c.pushPerDamage, c.maxPush, c.neighbourShare, c.testPush);
	}

	// Reglages natifs du jeu (Fallout.ini et GMST, meme structure en memoire) : ecrits seulement s'ils sont presents
	// dans notre .ini, dans la section indiquee.
	struct GameSetting { const char* section; const char* key; UInt32 addr; bool isFloat; };
	const GameSetting kGameSettings[] = {
		{"RagdollAnim", "bRagdollFeedback", ini::bRagdollFeedback, false},
		{"RagdollAnim", "bRagdollAnim", ini::bRagdollAnim, false},
		{"RagdollAnim", "bPoseMatching", ini::bPoseMatching, false},
		{"RagdollAnim", "fHierarchyGain", ini::fHierarchyGain, true},
		{"RagdollAnim", "fVelocityDamping", ini::fVelocityDamping, true},
		{"RagdollAnim", "fAccelerationGain", ini::fAccelerationGain, true},
		{"RagdollAnim", "fVelocityGain", ini::fVelocityGain, true},
		{"RagdollAnim", "fPositionGain", ini::fPositionGain, true},
		{"RagdollAnim", "fPositionMaxLinearVelocity", ini::fPositionMaxLinearVelocity, true},
		{"RagdollAnim", "fPositionMaxAngularVelocity", ini::fPositionMaxAngularVelocity, true},
		{"RagdollAnim", "fSnapGain", ini::fSnapGain, true},
		{"RagdollAnim", "fSnapMaxLinearVelocity", ini::fSnapMaxLinearVelocity, true},
		{"RagdollAnim", "fSnapMaxAngularVelocity", ini::fSnapMaxAngularVelocity, true},
		{"RagdollAnim", "fSnapMaxLinearDistance", ini::fSnapMaxLinearDistance, true},
		{"RagdollAnim", "fSnapMaxAngularDistance", ini::fSnapMaxAngularDistance, true},
		{"RagdollAnim", "uiFeedbackTimeout", ini::uiFeedbackTimeout, false},
		// poussee que le jeu donne lui-meme aux corps (dont la « kill impulse » des armes), au centre du corps
		{"Death", "fVanillaImpulseMult", gmst::fGameplayImpulseMultBiped, true},
	};

	// Les reglages du moteur sont globaux : restaurer seulement les valeurs encore a nous
	// quand le mod est desactive ou une cle commentee, sans ecraser une modification d'un autre mod.
	struct SettingOverride
	{
		bool owned = false;
		UInt32 original = 0, applied = 0;
		UInt32 Restore(UInt32 current)
		{
			UInt32 result = owned && current == applied ? original : current;
			owned = false;
			return result;
		}
		UInt32 Set(UInt32 current, UInt32 next)
		{
			if (!owned || current != applied) original = current;
			owned = true;
			applied = next;
			return next;
		}
	};
	SettingOverride g_overrides[sizeof(kGameSettings)/sizeof(kGameSettings[0])];

	void ApplyGameSettings()
	{
		for (unsigned i=0; i<sizeof(kGameSettings)/sizeof(kGameSettings[0]); ++i)
		{
			const GameSetting& s = kGameSettings[i];
			void* setting = (void*)s.addr;
			const char* name = At<const char*>(setting, ini::kName);
			char buf[64];
			GetPrivateProfileStringA(s.section, s.key, "", buf, sizeof(buf), g_iniPath);
			UInt32 before = At<UInt32>(setting, ini::kValue), after = before;
			bool apply = g_cfg.enabled && buf[0];
			UInt32 value = 0;
			if (apply && s.isFloat)
			{
				float v = (float)atof(buf);
				apply = std::isfinite(v);
				memcpy(&value,&v,sizeof(value));
			}
			else if (apply) value = (UInt32)atoi(buf);
			after = apply ? g_overrides[i].Set(before,value) : g_overrides[i].Restore(before);
			if (after != before) At<UInt32>(setting,ini::kValue)=after;
			if (s.isFloat)
			{
				float b,v;
				memcpy(&b,&before,sizeof(b)); memcpy(&v,&after,sizeof(v));
				Log("  %-32s %g -> %g",name ? name : s.key,b,v);
			}
			else Log("  %-32s %u -> %u",name ? name : s.key,before,after);
		}
	}

	void CheckIniChanged()
	{
		DWORD now = GetTickCount();
		if (now - g_lastIniCheck < 1000) return;
		g_lastIniCheck = now;
		FILETIME t;
		if (!IniWriteTime(t) || !CompareFileTime(&t, &g_iniTime)) return;
		Log("Reglages modifies (menu MCM ou fichier) : relecture");
		LoadConfig();
		ApplyGameSettings();
	}

	// Temps de jeu, pas le temps mural : suit le ralenti VATS comme xNVSE. Un long blocage ne
	// produit pas un rattrapage violent. Ce callback reste une fois par image, pas un sous-pas Havok.
	struct ReactionClock
	{
		double ms = 10000.0; // 0 est reserve aux timers inactifs
		float dt=0.f,observationDt=0.f;
		bool discontinuity=false,resyncOnResume=false;
		void SuspendUnknown()
		{
			dt=observationDt=0.f;discontinuity=false;resyncOnResume=true;
		}
		void Advance(float seconds,bool paused)
		{
			dt=observationDt=0.f;discontinuity=false;
			if(paused) return;
			if(!std::isfinite(seconds)||seconds<0.f) {SuspendUnknown();return;}
			if(seconds==0.f) return;
			// Les forces restent plafonnees a 50 ms, les mesures cinematiques
			// utilisent le vrai intervalle jusqu'a 75 ms (environ 14 FPS).
			discontinuity=resyncOnResume||seconds>0.07501f;
			resyncOnResume=false;
			observationDt=fminf(seconds,0.075f);
			dt=fminf(0.05f,seconds);
			ms+=double(dt)*1000.0;
		}
		DWORD Now() const { return static_cast<DWORD>(static_cast<std::uint64_t>(ms)); }
	};
	ReactionClock g_clock;
	DWORD ReactionNow() { return g_clock.Now(); }

	void ReadGameClock()
	{
		__try
		{
			bool paused = *(void**)gameclock::kPauseMenu != nullptr;
			void* console = ((void*(__cdecl*)(bool))gameclock::kConsoleSingleton)(false);
			if (console && ((bool(__thiscall*)(void*))gameclock::kConsoleIsOpen)(console)) paused = true;
			float seconds = *(float*)gameclock::kSecondsPassed;
			double vats = ((double(__thiscall*)(void*))gameclock::kVatsMultiplier)((void*)gameclock::kVatsObject);
			g_clock.Advance(seconds * float(vats), paused);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			static bool warned = false;
			if (!warned) { warned = true; Log("ERREUR : lecture de l'horloge moteur impossible, reactions suspendues"); }
			g_clock.SuspendUnknown();
		}
	}

	// ------------------------------------------------------------------ petits vecteurs
	struct V3 { float x, y, z; };
	V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
	V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
	V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
	float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
	float Len(V3 a) { return sqrtf(Dot(a, a)); }
	bool Finite(V3 a) { return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z); }
	V3 Norm(V3 a) { float l = Len(a); return std::isfinite(l)&&l > 1e-5f ? a * (1.f / l) : V3{0, 0, 0}; }
	V3 Load3(const void* base, UInt32 off) { const float* f = &At<float>(base, off); return {f[0], f[1], f[2]}; }

	// ------------------------------------------------------------------ corps physiques d'un acteur
	struct Body
	{
		const char* name;
		UInt8* rb;      // hkpRigidBody*
		int parent;     // indice du corps ancetre le plus proche, -1 pour la racine
	};
	constexpr int kMaxBodies = 64;

	UInt8* RigidBodyOf(void* node)
	{
		void* coll = At<void*>(node, ni::kCollisionObject);
		if (!coll) return nullptr;
		void* wo = At<void*>(coll, ni::kCollision_WorldObject);
		if (!wo) return nullptr;
		UInt8* hko = At<UInt8*>(wo, ni::kBhkRef_HkObject);
		if (!hko || At<UInt8>(hko, hk::kCollisionType) != 1) return nullptr;
		return hko;
	}

	bool IsNode(void* obj)
	{
		using Fn = void* (__thiscall*)(void*);
		void** vtbl = *(void***)obj;
		return ((Fn)vtbl[ni::kVtbl_GetNiNode / 4])(obj) != nullptr;
	}

	void CollectRec(void* node, int parentBody, Body* out, int& n, int depth, int& remaining)
	{
		if (!node || depth > 48 || n >= kMaxBodies || remaining<=0) return;
		--remaining;
		int here = parentBody;
		if (UInt8* rb = RigidBodyOf(node))
		{
			// Ne pas compter deux fois une collision partagee entre plusieurs noeuds.
			int existing=-1;
			for(int k=0;k<n;++k) if(out[k].rb==rb) { existing=k; break; }
			if(existing<0) { out[n]={At<const char*>(node,ni::kName),rb,parentBody}; here=n++; }
		}
		if (!IsNode(node)) return;
		void** data = At<void**>(node, ni::kChildren + 4);
		UInt16 count = At<UInt16>(node, ni::kChildren + 0xA);
		for (UInt16 i = 0; data && i < count && remaining>0; ++i)
			if (data[i]) CollectRec(data[i], here, out, n, depth + 1, remaining);
	}

	// Lit l'arbre 3D sous protection : une adresse invalide ne fait pas planter le jeu, elle renvoie 0 corps.
	int CollectBodies(void* ref, Body* out)
	{
		int n = 0;
		__try
		{
			void* rs = At<void*>(ref, refr::kRenderState);
			void* root = rs ? At<void*>(rs, refr::kRenderRoot) : nullptr;
			int remaining=4096;
			CollectRec(root,-1,out,n,0,remaining);
			if(remaining<=0 || n>=kMaxBodies) return 0;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			Log("ERREUR : lecture du squelette impossible (exception %08X)", GetExceptionCode());
			return 0;
		}
		return n;
	}

	V3 BodyCenter(UInt8* rb) { return Load3(rb, hk::kCenterOfMass); }

	// Reveille le corps apres un changement de vitesse (fonction du jeu ; rien dans le programme de test)
	void Wake(UInt8* rb)
	{
#ifndef RR_TEST
		((void(__thiscall*)(void*))hk::kAddr_UpdateMotion)(rb);
#else
		(void)rb;
#endif
	}

	// Impulsion J (unites Havok) au point p (monde, unites Havok) sur un corps dynamique : vitesse lineaire J/m,
	// vitesse angulaire I^-1 (r x J), avec I^-1 diagonale dans le repere du corps.
	struct ImpulseWrite {V3 linear,angular;};
	bool PrepareImpulse(UInt8* rb,V3 J,V3 p,ImpulseWrite& out)
	{
		if(!rb) return false;
		UInt8 type = At<UInt8>(rb, hk::kMotionType);
		if (!hk::IsDynamic(type)) return false;
		float invMass = At<float>(rb, hk::kInvMass);
		if(!(invMass>0.f) || !std::isfinite(invMass) || !Finite(J) || !Finite(p)) return false;
		V3 r = p - BodyCenter(rb);
		V3 L = Cross(r, J);
		V3 c0 = Load3(rb, hk::kRotation), c1 = Load3(rb, hk::kRotation + 0x10), c2 = Load3(rb, hk::kRotation + 0x20);
		V3 inv = Load3(rb, hk::kInvInertia);
		V3 local = {Dot(c0, L) * inv.x, Dot(c1, L) * inv.y, Dot(c2, L) * inv.z};
		V3 dw = c0 * local.x + c1 * local.y + c2 * local.z;
		V3 dv = J * invMass;
		if(!Finite(inv)||inv.x<0.f||inv.y<0.f||inv.z<0.f||!Finite(dv)||!Finite(dw)) return false;
		out.linear=Load3(rb,hk::kLinVelocity)+dv;
		out.angular=Load3(rb,hk::kAngVelocity)+dw;
		return Finite(out.linear)&&Finite(out.angular);
	}
	void WriteImpulse(UInt8* rb,const ImpulseWrite& v)
	{
		float* lv=&At<float>(rb,hk::kLinVelocity),*av=&At<float>(rb,hk::kAngVelocity);
		lv[0]=v.linear.x;lv[1]=v.linear.y;lv[2]=v.linear.z;
		av[0]=v.angular.x;av[1]=v.angular.y;av[2]=v.angular.z;
	}
	bool ApplyImpulse(UInt8* rb,V3 J,V3 p)
	{
		ImpulseWrite v;
		if(!PrepareImpulse(rb,J,p,v)) return false;
		WriteImpulse(rb,v);Wake(rb);
		return true;
	}
	// Prevalider les deux changements lineaires ET angulaires. Un objet fixe ou
	// anime fournit une reaction externe et n'est jamais modifie.
	bool ApplyContactPair(UInt8* hand,UInt8* other,V3 J,V3 point)
	{
		if(!hand||!other||hand==other) return false;
		UInt8 type=At<UInt8>(other,hk::kMotionType);
		bool dynamic=hk::IsDynamic(type);
		if(!dynamic&&type!=hk::kFixed&&type!=hk::kKeyframed) return false;
		ImpulseWrite a,b;
		if(!PrepareImpulse(hand,J,point,a)||(dynamic&&!PrepareImpulse(other,J*-1.f,point,b))) return false;
		WriteImpulse(hand,a);
		if(dynamic) WriteImpulse(other,b);
		Wake(hand);if(dynamic) Wake(other);
		return true;
	}

	// ------------------------------------------------------------------ utilitaires acteurs
	bool IsActor(void* ref)
	{
		if (!ref) return false;
		UInt8 t = At<UInt8>(ref, form::kTypeID);
		return t == form::kType_Character || t == form::kType_Creature;
	}
	void* Player() { return *(void**)player::kAddr_PlayerCharacter; }
	bool IsDead(void* actorRef) { UInt32 s = At<UInt32>(actorRef, actor::kLifeState); return s == 1 || s == 2; }
	UInt32 RefID(void* ref) { return ref ? At<UInt32>(ref, form::kRefID) : 0; }

	void* HitDataOf(void* actorRef)
	{
		void* process = At<void*>(actorRef, actor::kProcess);
		if (!process) return nullptr;
		using Fn = void* (__thiscall*)(void*);
		void** vtbl = *(void***)process;
		return ((Fn)vtbl[actor::kProcess_GetHitData / 4])(process);
	}

	int NearestBody(const Body* b, int n, V3 p)
	{
		int best = -1;
		float bestD = 1e30f;
		for (int i = 0; i < n; ++i)
		{
			float d = Len(BodyCenter(b[i].rb) - p);
			if (d < bestD) { bestD = d; best = i; }
		}
		return best;
	}

	int FindBody(const Body* b, int n, const char* name)
	{
		for (int i = 0; i < n; ++i)
			if (b[i].name && !_stricmp(b[i].name, name)) return i;
		return -1;
	}

	// Etape 7 : roles des os sur n'importe quel squelette (creatures comprises), pas seulement l'humain.
	float MassOf(UInt8* rb) { float im=At<float>(rb,hk::kInvMass); float mass=im>0.f?1.f/im:0.f; return std::isfinite(mass)?mass:0.f; }

	float TotalMass(const Body* b, int n)
	{
		float m = 0.f;
		for (int k = 0; k < n; ++k) m += MassOf(b[k].rb);
		return m;
	}

	// torse : Bip01 Spine2 chez l'humain ; sinon le corps le plus lourd (le tronc d'un chien, d'un deathclaw...)
	int ChestOf(const Body* b, int n)
	{
		int i = FindBody(b, n, "Bip01 Spine2");
		if (i >= 0) return i;
		float best = -1.f;
		for (int k = 0; k < n; ++k)
			if (MassOf(b[k].rb) > best) { best = MassOf(b[k].rb); i = k; }
		return i;
	}

	// bassin : Bip01 Pelvis ; sinon le corps racine (sans parent)
	int PelvisOf(const Body* b, int n)
	{
		int i = FindBody(b, n, "Bip01 Pelvis");
		if (i >= 0) return i;
		for (int k = 0; k < n; ++k)
			if (b[k].parent < 0) return k;
		return -1;
	}

	bool HasChild(const Body* b, int n, int i)
	{
		for (int k = 0; k < n; ++k)
			if (b[k].parent == i) return true;
		return false;
	}

	// bouts des membres : corps sans enfant (mains, pieds, queue, tete...), hors torse
	int LimbEnds(const Body* b, int n, int chest, int* out, int max)
	{
		bool child[kMaxBodies]={};
		for(int k=0;k<n;++k) if(b[k].parent>=0 && b[k].parent<n) child[b[k].parent]=true;
		int c=0;
		for(int k=0;k<n&&c<max;++k) if(k!=chest&&!child[k]) out[c++]=k;
		return c;
	}

	// racines des membres : enfants directs du torse ou du bassin (bras, cuisses, cou...)
	int LimbRoots(const Body* b, int n, int chest, int pelvis, int* out, int max)
	{
		int c = 0;
		for (int k = 0; k < n && c < max; ++k)
			if (k != chest && k != pelvis && (b[k].parent == chest || b[k].parent == pelvis)) out[c++] = k;
		return c;
	}

	bool IsHumanoid(const Body* b, int n)
	{
		for(const char* name:{"Bip01 Pelvis","Bip01 L Hand","Bip01 R Hand","Bip01 L Foot","Bip01 R Foot","Bip01 L Calf","Bip01 R Calf"})
			if(FindBody(b,n,name)<0) return false;
		return true;
	}

	// Pousse le corps i (part 1) et ses voisins directs, parent et enfants (part fNeighbourShare).
	// Renvoie le nombre de corps effectivement pousses (0 si tout est anime).
	int PushBodyAndNeighbours(const Body* b, int n, int i, V3 J, V3 p)
	{
		if(i<0||i>=n||!Finite(J)||!Finite(p)) return 0;
		// Une impulsion totale, repartie sur les corps mobiles : ne pas multiplier la poussee par le nombre d'os.
		float weights[kMaxBodies]={},sum=0.f;
		for(int k=0;k<n;++k)
		{
			if(!hk::IsDynamic(At<UInt8>(b[k].rb,hk::kMotionType))||MassOf(b[k].rb)<=0.f) continue;
			float w=k==i?1.f:(k==b[i].parent||b[k].parent==i)?fmaxf(0.f,g_cfg.neighbourShare):0.f;
			weights[k]=w; sum+=w;
		}
		if(!(sum>0.f)) return 0;
		int pushed=0;
		for(int k=0;k<n;++k) if(weights[k]>0.f)
			pushed+=ApplyImpulse(b[k].rb,J*(weights[k]/sum),p)?1:0;
		return pushed;
	}

	// F8 : informations de diagnostic pour un futur hook Havok verifie. Lecture uniquement.
	void DumpFunctionBytes(UInt32 address,const char* name)
	{
#ifndef RR_TEST
		UInt8 bytes[16]={}; SIZE_T count=0;
		if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),bytes,sizeof(bytes),&count)||count!=sizeof(bytes))
		{ Log("Natif %s %08X : illisible",name,address); return; }
		char hex[49]={};
		for(unsigned i=0;i<sizeof(bytes);++i) snprintf(hex+i*3,sizeof(hex)-i*3,"%02X ",bytes[i]);
		Log("Natif %s %08X : %s",name,address,hex);
#else
		(void)address; (void)name;
#endif
	}
	void DumpNativePhysics(UInt8* rb)
	{
#ifndef RR_TEST
		__try
		{
			void* world=At<void*>(rb,hkworld::kWorldOfObject);
			void* sim=world?At<void*>(world,nativephysics::kWorldSimulation):nullptr;
			bool same=sim&&At<void*>(sim,nativephysics::kSimulationWorld)==world;
			float psi=same?At<float>(sim,nativephysics::kSimulationPsiTime):0.f;
			Log("Havok diagnostic : monde %p, simulation %p, monde coherent %d, PSI %.6f",world,sim,same,psi);
		}
		__except(EXCEPTION_EXECUTE_HANDLER) { Log("Havok diagnostic : lecture impossible"); }
		DumpFunctionBytes(nativephysics::kStepDeltaTime,"hkpWorld::stepDeltaTime");
		DumpFunctionBytes(nativephysics::kSetFeedbackActive,"SetRagdollFeedbackActive");
#else
		(void)rb;
#endif
	}

	void DumpBodies(void* ref)
	{
		Body b[kMaxBodies];
		int n = CollectBodies(ref, b);
		V3 pos = Load3(ref, refr::kPos);
		Log("=== Corps physiques de %08X (pos %.0f %.0f %.0f), %d corps, ragdoll controller %p",
			RefID(ref), pos.x, pos.y, pos.z, n, At<void*>(ref, actor::kRagdollController));
		int dynamic = 0;
		for (int i = 0; i < n; ++i)
		{
			UInt8 type = At<UInt8>(b[i].rb, hk::kMotionType);
			float invMass = At<float>(b[i].rb, hk::kInvMass);
			V3 c = BodyCenter(b[i].rb) * 7.f; // retour en unites du jeu, pour comparer avec pos
			dynamic += hk::IsDynamic(type) ? 1 : 0;
			Log("  [%2d] %-22s parent %2d  %-18s masse %6.2f  centre %.0f %.0f %.0f",
				i, b[i].name ? b[i].name : "?", b[i].parent, hk::MotionName(type),
				invMass > 0.f ? 1.f / invMass : 0.f, c.x, c.y, c.z);
		}
		Log("=== %d dynamiques / %d", dynamic, n);
		if(n>0) DumpNativePhysics(b[0].rb);
	}

	// ------------------------------------------------------------------ muscles pendant la chute (etape 4)
	// Inspire de Skyrim Delirium : le ragdoll du jeu reste le corps, on lui ajoute des « muscles » a chaque image.
	// 1. Tension : chaque articulation freine la rotation de l'os par rapport a son parent (le cou plus fort),
	//    l'effort etant partage entre les deux os selon leur inertie : rien ne tourne « tout seul ».
	// 2. Reflexe de protection : chaque main est tiree vers un point devant et sous la poitrine, dans le sens de la
	//    chute (pour se rattraper), avec la force opposee sur la poitrine : le corps entier n'est pas propulse.
	// Les axes locaux des os de New Vegas ne sont pas documentes : tout est exprime dans l'espace du monde.
	// Etape 6 : element du coup
	enum Element { kElem_None = 0, kElem_Fire, kElem_Shock };
	const char* ElementName(int e) { return e == kElem_Fire ? "feu" : e == kElem_Shock ? "electricite" : ""; }

	// Profil continu, pas d'animation de mort preenregistree. Les durees restent dans la plage MCM.
	enum class HitRegion { Torso, Head, Leg, Arm };
	struct DeathMotion
	{
		float timeBias=0.5f, hold=0.7f, tempo=1.f, phase=0.f, floorCurl=0.6f;
	};
	float Unit(float x) { return fminf(1.f,fmaxf(0.f,x)); }
	DeathMotion ChooseDeathMotion(HitRegion region,float severity,float random)
	{
		float s=Unit(severity),r=Unit(random);
		DeathMotion v;
		float bias=region==HitRegion::Head?0.35f:region==HitRegion::Leg?0.20f:region==HitRegion::Arm?-0.12f:0.f;
		v.timeBias=Unit(0.20f+0.80f*r-0.50f*s-bias);
		v.hold=0.76f-0.25f*s-(region==HitRegion::Leg?0.18f:region==HitRegion::Head?0.20f:0.f);
		v.tempo=0.84f+0.26f*r+(region==HitRegion::Leg?0.12f:0.f);
		v.phase=r*6.2831853f;
		v.floorCurl=0.48f+0.24f*r+(region==HitRegion::Torso?0.08f:0.f);
		return v;
	}

	// Etape 5 : facon de mourir, choisie au coup fatal (inspire du mod Ragdolls) ; etape 6 : feu, electricite,
	// explosion, aussi pour une chute
	struct DeathStyle
	{
		bool grab;        // une main va sur la plaie
		int grabHand;     // 0 gauche, 1 droite
		char wound[32];   // os touche
		V3 woundLocal;    // point de la plaie dans le repere de l'os
		int element;      // Element : le feu fait battre bras et jambes, l'electricite fait trembler
		bool explosion;   // projete en l'air : bras en moulinet et jambes qui pedalent tant qu'il vole
		bool balance;     // agonie debout facon Euphoria : cherche son equilibre, fait des pas, encaisse, puis lache
		bool writhe;      // une fois au sol, se tord quelques secondes (mains vers le ventre, jambes repliees)
		bool limp;        // s'effondre net, sans muscles (option tir a la tete)
		bool headWound;   // touche a la tete : la tete ballotte pendant l'agonie
		float upTime;     // duree de l'agonie debout, secondes (raccourcie par chaque balle encaissee)
		UInt32 attackerID; // celui qui l'a tue : il le regarde en titubant
		char hitLeg, hitArm; // membre touche par le coup fatal : 0 aucun, 1 gauche, 2 droit
		DeathMotion motion;
	};

	// cote et type d'un os humain, d'apres son nom (« Bip01 L Thigh »...)
	int SideOf(const char* nm) { return strstr(nm, " L ") ? 0 : strstr(nm, " R ") ? 1 : -1; }
	bool IsLegBone(const char* nm) { return strstr(nm, "Thigh") || strstr(nm, "Calf") || strstr(nm, "Foot"); }
	bool IsArmBone(const char* nm)
	{
		return strstr(nm, "Clavicle") || strstr(nm, "Arm") || strstr(nm, "arm") || strstr(nm, "Hand"); // UpperArm, Forearm
	}

	// direction aleatoire, unitaire
	V3 RandomDir()
	{
		for (;;)
		{
			V3 v = {(float)rand() / RAND_MAX * 2.f - 1.f, (float)rand() / RAND_MAX * 2.f - 1.f, (float)rand() / RAND_MAX * 2.f - 1.f};
			float l = Len(v);
			if (l > 0.1f && l <= 1.f) return v * (1.f / l);
		}
	}

	// Repere d'un os : 3 colonnes de rotation (hkMatrix3x4)
	V3 ToWorld(UInt8* rb, V3 l)
	{
		return Load3(rb, hk::kRotation) * l.x + Load3(rb, hk::kRotation + 0x10) * l.y + Load3(rb, hk::kRotation + 0x20) * l.z;
	}
	V3 ToLocal(UInt8* rb, V3 w)
	{
		return {Dot(Load3(rb, hk::kRotation), w), Dot(Load3(rb, hk::kRotation + 0x10), w), Dot(Load3(rb, hk::kRotation + 0x20), w)};
	}

	// Rotations des os : matrice 3x3 par colonnes (R * v = c0 v.x + c1 v.y + c2 v.z), comme hkMatrix3 de Havok
	struct M3 { V3 c[3]; };
	M3 RotOf(UInt8* rb) { return {{Load3(rb, hk::kRotation), Load3(rb, hk::kRotation + 0x10), Load3(rb, hk::kRotation + 0x20)}}; }
	V3 MulV(const M3& a, V3 v) { return a.c[0] * v.x + a.c[1] * v.y + a.c[2] * v.z; }
	M3 Mul(const M3& a, const M3& b) { return {{MulV(a, b.c[0]), MulV(a, b.c[1]), MulV(a, b.c[2])}}; }
	M3 Tr(const M3& a)
	{
		return {{{a.c[0].x, a.c[1].x, a.c[2].x}, {a.c[0].y, a.c[1].y, a.c[2].y}, {a.c[0].z, a.c[1].z, a.c[2].z}}};
	}
	float El(const M3& a, int row, int col) { const V3& c = a.c[col]; return row == 0 ? c.x : row == 1 ? c.y : c.z; }
	// rotation -> axe x angle (radians) ; 0 pour une rotation nulle (ou d'un demi-tour, rare ici)
	V3 RotVec(const M3& r)
	{
		float cosA = (El(r, 0, 0) + El(r, 1, 1) + El(r, 2, 2) - 1.f) * 0.5f;
		if (cosA > 1.f) cosA = 1.f;
		if (cosA < -1.f) cosA = -1.f;
		V3 v = {El(r, 2, 1) - El(r, 1, 2), El(r, 0, 2) - El(r, 2, 0), El(r, 1, 0) - El(r, 0, 1)}; // 2 sin(a) x axe
		float s = Len(v);
		if (s >= 1e-5f) return v * (atan2f(0.5f*s,cosA) / s);
		if (cosA >= 0.f) return v*0.5f; // evite la perte de precision d'acos pres de zero
		// Demi-tour : le vecteur antisymetrique s'annule, retrouver l'axe depuis la diagonale.
		V3 axis = {sqrtf(fmaxf(0.f, (El(r,0,0)+1.f)*0.5f)),
			sqrtf(fmaxf(0.f, (El(r,1,1)+1.f)*0.5f)), sqrtf(fmaxf(0.f, (El(r,2,2)+1.f)*0.5f))};
		if (axis.x >= axis.y && axis.x >= axis.z && axis.x > 1e-5f)
		{ axis.y = (El(r,0,1)+El(r,1,0))/(4.f*axis.x); axis.z = (El(r,0,2)+El(r,2,0))/(4.f*axis.x); }
		else if (axis.y >= axis.z && axis.y > 1e-5f)
		{ axis.x = (El(r,0,1)+El(r,1,0))/(4.f*axis.y); axis.z = (El(r,1,2)+El(r,2,1))/(4.f*axis.y); }
		else if (axis.z > 1e-5f)
		{ axis.x = (El(r,0,2)+El(r,2,0))/(4.f*axis.z); axis.y = (El(r,1,2)+El(r,2,1))/(4.f*axis.z); }
		return Norm(axis) * acosf(cosA);
	}

	// Gravite du monde physique ou se trouve le corps (unites Havok/s2)
	V3 GravityOf(UInt8* rb)
	{
		void* world = At<void*>(rb, hkworld::kWorldOfObject);
		V3 g = world ? Load3(world, hkworld::kGravity) : V3{0, 0, -9.8f};
		if (!Finite(g) || Len(g) < 0.1f || Len(g) > 1000.f) g = {0, 0, -9.8f};
		static bool logged = false;
		if (!logged) { logged = true; Log("Gravite Havok : %.2f %.2f %.2f", g.x, g.y, g.z); }
		return g;
	}

	bool Chance(float p) { return p > 0.f && (float)rand() / RAND_MAX < p; }

	// Chaque ancre est validee par la liste de contacts courante avant lecture du corps externe.
	struct GripState
	{
		UInt8* other;
		V3 localAnchor;
		DWORD start, cooldown;
	};
	struct PsiSample
	{
		const void* world;
		float last;
		bool initialized;
		// 0 = aucune avance, -1 = nouveau monde, horloge invalide ou recalage.
		float Advance(const void* w, float time)
		{
			if(!w||!std::isfinite(time)||time<0.f) {*this=PsiSample{};return -1.f;}
			if(!initialized||world!=w||time<last||time-last>0.05001f)
			{world=w;last=time;initialized=true;return -1.f;}
			float dt=time-last;
			if(dt<0.00001f) return 0.f;
			last=time;
			return fminf(0.05f,dt);
		}
	};

	// Etat des reactions au sol. Un timer seul ne suffit pas a prouver qu'un corps est pose.
	struct FloorPhase
	{
		float quiet;
		float started;
		float previousVz, unstable;
		bool sampled, entered, active;
		void RememberVelocity(float vz)
		{
			if(sampled&&std::isfinite(vz)) previousVz=vz;
			else if(!std::isfinite(vz)) {sampled=false;quiet=unstable=0.f;active=false;}
		}
		bool Observe(float dt,float h,float g,float relativeHeight,float speed,float angular,float vz,bool support,bool requireSupport)
		{
			if(!(dt>0.f&&h>0.f&&g>0.f)||!std::isfinite(h)||!std::isfinite(g)||!std::isfinite(speed)||!std::isfinite(vz)||
				!std::isfinite(relativeHeight)||!std::isfinite(angular))
			{ quiet=unstable=0.f; sampled=active=false; return false; }
			float t0=sqrtf(h/g);
			bool stableAcceleration=sampled&&fabsf(vz-previousVz)/dt<0.65f*g;
			previousVz=vz; sampled=true;
			// Hysteresis : les gestes au sol ne doivent pas eux-memes faire sortir le controleur.
			if(active)
			{
				bool clearlyAirborne=relativeHeight>=0.62f*h||speed>=0.65f*h/t0||angular>=3.2f/t0;
				bool unstableContact=requireSupport?!support:(!support&&!stableAcceleration&&vz<0.f);
				unstable=unstableContact?unstable+dt:0.f;
				if(!clearlyAirborne&&unstable<0.10f) return true;
				active=false; quiet=unstable=0.f;
				return false;
			}
			bool low=relativeHeight<0.42f*h;
			bool slow=speed<0.25f*h/t0&&angular<1.6f/t0;
			bool candidate=low&&slow&&(support||(!requireSupport&&stableAcceleration));
			quiet=candidate?fminf(0.35f,quiet+dt):0.f;
			active=quiet>=0.18f;
			return active;
		}
	};
	float CurlRadius(float rest,float curl) { return fmaxf(0.f,rest)*Unit(curl); }
	bool ExtendFall(float age,float start,float configured)
	{
		return age-start<fminf(6.f,fmaxf(3.f,configured+1.5f));
	}

	// Un choc est infere de la variation de vitesse du centre de masse APRES retrait
	// de la gravite. Aucun nouvel offset, aucun ajout d'impulsion. Un rebond peut
	// orienter le reflexe, mais ne demontre ni le point de contact ni sa normale.
	struct FallReflex
	{
		V3 previous, approach;
		float mass, pulse, cooldown;
		bool sampled;
		void Observe(V3 v,float total,V3 gravity,float h,float dt,bool falling)
		{
			if(!Finite(v)||!Finite(gravity)||!(total>0.f&&h>0.f&&dt>0.f&&dt<=0.08f)||
				!std::isfinite(total)||!std::isfinite(h))
			{ *this=FallReflex{}; return; }
			pulse=falling?fmaxf(0.f,pulse-dt/0.24f):0.f;
			cooldown=fmaxf(0.f,cooldown-dt);
			float scale=sqrtf(h*Len(gravity));
			if(sampled&&fabsf(total-mass)<=0.02f*mass&&falling&&cooldown<=0.f&&scale>1e-4f)
			{
				V3 delta=v-previous-gravity*dt;
				float change=Len(delta);
				if(std::isfinite(change)&&change>0.18f*scale&&Len(previous)>0.25f*scale&&
					Dot(previous,delta)<-0.18f*scale*change)
				{
					approach=Norm(delta)*-1.f;
					pulse=Unit(0.35f+change/scale);
					cooldown=0.12f;
				}
			}
			previous=v; mass=total; sampled=true;
		}
	};
	// Observations locales : aucun pointeur natif conserve entre images.
	enum class LandingRegion { None, Head, Torso, LeftArm, RightArm, LeftLeg, RightLeg };
	struct LandingContact
	{
		float previousVz[kMaxBodies];
		bool sampled[kMaxBodies],comSampled;
		float previousComVz;
		UInt32 signature;
		LandingRegion region;
		float pulse,recent,roll;
	};
	struct GroundRest
	{
		float quiet,releaseAt;
		bool releasing;
	};
	// Observation cinematique des pattes sans acces aux contacts natifs.
	// La stabilite verticale est seulement un indice d'appui, pas une preuve.
	struct FootObservation
	{
		float previousVz,quiet;
		bool sampled;
		bool Observe(float vz,float gap,float below,float h,float g,float dt)
		{
			if(!std::isfinite(vz)||!std::isfinite(gap)||!std::isfinite(below)||!std::isfinite(h*g)||
				!(h>0.f&&g>0.f&&dt>0.f&&dt<=0.08f))
			{ *this=FootObservation{};return false; }
			float speed=sqrtf(h*g);
			bool falling=sampled&&vz-previousVz< -0.65f*g*dt;
			bool candidate=sampled&&!falling&&fabsf(vz)<0.30f*speed&&gap<=0.30f*h&&below>=0.20f*h;
			quiet=candidate?fminf(0.20f,quiet+dt):0.f;
			previousVz=vz;sampled=true;
			return quiet>=0.055f;
		}
	};
	// Ancre locale du pas sur un support mobile. L'adresse n'est qu'une clef :
	// elle doit correspondre a un contact retrouve AVANT toute lecture.
	struct StepAnchor
	{
		UInt8* surface;
		V3 localStart,localTarget;
	};
	// Observation avant les impulsions du controleur de marche.
	struct BalanceArmObservation
	{
		V3 spine,angular,velocity,capture;
		float h,t0,imbalance;
		bool valid;
	};
	struct MuscleTask
	{
		UInt32 refID;    // 0 = case libre
		void* ref;
		DWORD start;
		DWORD last;
		float duration;  // secondes
		bool dying;      // a la mort, les muscles lachent progressivement
		V3 fallDir;      // horizontal, unitaire
		float reach;     // longueur du bras (epaule -> main), unites Havok, mesuree a la premiere image
		DeathStyle death;
		V3 flail[2];     // feu : direction ou chaque main bat, changee toutes les fFlailTimer s
		DWORD nextFlail;
		int stepFoot;    // agonie : pied qui fait le pas en cours (0 gauche, 1 droit, -1 aucun)
		DWORD stepEnd;   // fin du pas en cours (mode historique)
		DWORD stepStarted; // horloge de debut, difference modulo 2^32
		V3 stepTarget;   // ou le pied va se poser
		// pose debout photographiee a la mort : rotation de chaque os par rapport a son parent, vers laquelle ses
		// muscles d'articulation le ramenent (methode de Skyrim Delirium : la pose animee du PNJ est tenue)
		bool hasPose;
		bool standingPose;
		int poseCount;
		UInt32 poseSignature;
		M3 pose[kMaxBodies];
		// equilibre des humains : mesures prises debout, au debut de l'agonie (h0 = 0 : pas de modele de jambes)
		float h0;          // hauteur du bassin au-dessus des pieds
		float groundZ;     // hauteur du sol sous ses pieds
		float stanceWidth; // ecart entre ses pieds
		V3 headFwd;        // « devant » dans le repere de la tete
		float legPower[2]; // force de chaque jambe (1 ; fWoundedLimb si elle est touchee)
		float armPower[2];
		DWORD flinchUntil; // une balle vient de toucher le tronc : le dos se plie un instant
		DWORD lastStepEnd;
		V3 stepStart;
		float stepDur;     // duree du pas en cours, secondes
		float adaptiveLift;
		DWORD nextStepProbe;
		int steps;         // nombre de pas faits (journal)
		float airTime;     // temps passe sans pied pose
		float fallTime;    // duree de la chute (ecourtee quand il est au sol)
		bool fell;         // la chute a commence (sens de chute mesure)
		float imbalance;   // 0 = stable, 1 = en train de partir
		V3 errDir;         // de quel cote il part (horizontal, unitaire)
		bool liveBalance;
		DWORD braceCheck[2];
		V3 braceTarget[2];
		bool braceValid[2];
		UInt8* braceObject[2];
		GripState grip[2];
		PsiSample psi;
		bool awaitDynamic;
		bool nativeTask;
		bool livePose;
		bool recovery;
		V3 chestForwardLocal;
		DWORD recoveryStart;
		int recoveryStage;
		int creatureFeetCount;
		int creatureFeet[16]; // indices de squelette, seulement avec signature identique
		float creatureHeight;
		float bodyScale;
		float armReach[2],legRest[2];
		FloorPhase floor;
		FallReflex reflex;
		float armSegments[2][2],legSegments[2][2];
		V3 guardOffset[2];
		bool guardInitialized[2];
		float protectionBlend;
		float floorBlend;
		bool balanceGrounded[2]; // contacts estimes avant nos impulsions
		float loadShare[2];
		V3 stepArc;
		float jointFatigue[kMaxBodies],legFatigue[2],armFatigue[2],trunkFatigue;
		UInt32 fatigueSignature;
		V3 floorOffset[2];
		bool floorTargetInitialized[2];
		FootObservation creatureObservation[16];
		float creatureProbeTime;
		V3 predictedImpact;
		DWORD nextImpactProbe;
		bool predictedImpactValid;
		V3 headDriveLocal;
		StepAnchor stepAnchor;
		bool observedKnockdown,needsKnockdown;
		UInt32 taskSerial;
		float recoveryStable;
		float elementClock;
		UInt32 geometrySignature;
		BalanceArmObservation balanceArmSample;
		float balanceArmDemand;
		V3 balanceArmOffset[2]; // dans le repere du tronc
		bool balanceArmInitialized[2];
		float kneeYield[2]; // relachement local, pas une mesure d'angle articulaire
		float stanceVital;
		bool stanceObserved,stanceInterrupted;
		LandingContact landing;
		GroundRest floorRest;
	};
	constexpr int kMaxMuscles = 24;
	SInt32 KnockedState(void* actorRef); // plus bas
	bool IsHighProcess(void* actorRef);
	MuscleTask g_muscles[kMaxMuscles] = {};
	UInt32 g_nextTaskSerial=0;

	void ClearMuscles() { memset(g_muscles, 0, sizeof(g_muscles)); }

	// Ne reutilise pas les rotations capturees si l'arbre des os a change (meme nombre, autre ordre).
	UInt32 BodySignature(const Body* b, int n)
	{
		UInt32 hash = 2166136261u;
		for (int k=0;k<n;++k)
		{
			hash = (hash ^ UInt32(b[k].parent+1))*16777619u;
			if (b[k].name)
				for (const unsigned char* p=(const unsigned char*)b[k].name; *p; ++p) hash=(hash^*p)*16777619u;
			hash = (hash ^ 255u)*16777619u;
		}
		return hash;
	}

	// Profil morphologique prudent : selectionner les extremites distales des membres porteurs nommes.
	// Ne pas prendre tete, queue, ailes ou pinces pour des pieds.
	bool ContainsToken(const char* text,const char* token)
	{
		if(!text) return false;
		size_t len=strlen(token);
		for(const char* p=text;*p;++p) if(!_strnicmp(p,token,len)) return true;
		return false;
	}
	bool ExcludedSupportBranch(const char* name)
	{
		for(const char* token:{"tail","head","neck","jaw","wing","antenna","hand","arm","finger","pincer","tentacle"})
			if(ContainsToken(name,token)) return true;
		return false;
	}
	bool FootName(const char* name)
	{
		for(const char* token:{"foot","feet","paw","hoof","tars","ankle"})
			if(ContainsToken(name,token)) return true;
		return false;
	}
	bool SupportLimbName(const char* name)
	{
		if(ExcludedSupportBranch(name)) return false;
		return FootName(name)||ContainsToken(name,"leg")||ContainsToken(name,"toe")||ContainsToken(name,"claw");
	}
	int SupportLimbs(const Body* b,int n,int chest,int* feet,int cap)
	{
		if(n<=0||n>kMaxBodies||cap<=0) return 0;
		bool named[kMaxBodies]={}, hasDescendant[kMaxBodies]={};
		for(int k=0;k<n;++k)
		{
			if(k==chest||!SupportLimbName(b[k].name)) continue;
			bool allowed=true,footAncestor=false,legAncestor=false;
			for(int p=b[k].parent,guard=0;p>=0&&p<n&&guard<n&&p!=chest;p=b[p].parent,++guard)
			{
				if(ExcludedSupportBranch(b[p].name)) {allowed=false;break;}
				footAncestor|=FootName(b[p].name);legAncestor|=ContainsToken(b[p].name,"leg");
			}
			bool digit=ContainsToken(b[k].name,"toe")||ContainsToken(b[k].name,"claw");
			// Plusieurs doigts/griffe d'une meme patte ne sont pas plusieurs appuis.
			if(digit&&footAncestor) allowed=false;
			if(ContainsToken(b[k].name,"claw")&&!FootName(b[k].name)&&!legAncestor) allowed=false;
			named[k]=allowed;
		}
		for(int k=0;k<n;++k) if(named[k])
		{
			for(int p=b[k].parent,guard=0;p>=0&&p<n&&guard<n;p=b[p].parent,++guard)
				if(named[p]) hasDescendant[p]=true;
		}
		int count=0;
		for(int k=0;k<n&&count<cap;++k) if(named[k]&&!hasDescendant[k]) feet[count++]=k;
		return count;
	}
	const char* MorphologyName(int count)
	{
		return count==2?"bipede":count==3||count==4?"quadrupede":count>=5?"multipede":"inconnue";
	}
	bool CaptureCreatureProfile(MuscleTask& m,const Body* b,int n)
	{
		int chest=ChestOf(b,n);
		if(chest<0) return false;
		int count=SupportLimbs(b,n,chest,m.creatureFeet,16),good=0;
		V3 c=BodyCenter(b[chest].rb); float height=0.f;
		for(int j=0;j<count;++j)
		{
			int k=m.creatureFeet[j];
			V3 offset=c-BodyCenter(b[k].rb);float h=offset.z;
			if(!Finite(offset)||h<=0.01f||h<0.18f*Len(offset)) continue;
			m.creatureFeet[good++]=k; height+=h;
		}
		m.creatureFeetCount=good;
		m.creatureHeight=good>=2?height/good:0.f;
		m.creatureProbeTime=0.f;memset(m.creatureObservation,0,sizeof(m.creatureObservation));
		if(g_cfg.verbose) Log("Profil creature %08X : %s, %d membres porteurs, hauteur %.2f",m.refID,MorphologyName(good),good,m.creatureHeight);
		return good>=2&&m.creatureHeight>0.f;
	}

	// Les longueurs capturees sont anatomiques, independantes de la position verticale.
	// Ne pas reduire a chaque image la longueur cible d'un membre replie.
	void CaptureLimbLengths(MuscleTask& m,const Body* b,int n,UInt32 signature=0)
	{
		m.bodyScale=m.reach=0.f;
		memset(m.armReach,0,sizeof(m.armReach));memset(m.legRest,0,sizeof(m.legRest));
		memset(m.armSegments,0,sizeof(m.armSegments));memset(m.legSegments,0,sizeof(m.legSegments));
		m.geometrySignature=0;
		if(n<=0||n>kMaxBodies) return;
		m.geometrySignature=signature?signature:BodySignature(b,n);
		int pelvis=PelvisOf(b,n),chest=ChestOf(b,n);
		if(chest<0) return;
		V3 center=BodyCenter(b[chest].rb);
		float extent=0.f;
		for(int k=0;k<n;++k)
		{
			float d=Len(BodyCenter(b[k].rb)-center);
			if(std::isfinite(d)&&d>extent) extent=d;
		}
		m.bodyScale=extent;
		const char* arm[2][3]={{"Bip01 L UpperArm","Bip01 L Forearm","Bip01 L Hand"},{"Bip01 R UpperArm","Bip01 R Forearm","Bip01 R Hand"}};
		const char* leg[2][2]={{"Bip01 L Calf","Bip01 L Foot"},{"Bip01 R Calf","Bip01 R Foot"}};
		for(int s=0;s<2;++s)
		{
			int shoulder=FindBody(b,n,arm[s][0]),elbow=FindBody(b,n,arm[s][1]),hand=FindBody(b,n,arm[s][2]);
			if(shoulder>=0&&hand>=0)
			{
				V3 p=BodyCenter(b[shoulder].rb),q=BodyCenter(b[hand].rb);
				float reach=elbow>=0?Len(p-BodyCenter(b[elbow].rb))+Len(q-BodyCenter(b[elbow].rb)):1.25f*Len(q-p);
				if(std::isfinite(reach)&&reach>0.f) m.armReach[s]=reach;
				if(elbow>=0)
				{
					float a=Len(p-BodyCenter(b[elbow].rb)),c=Len(q-BodyCenter(b[elbow].rb));
					if(std::isfinite(a)&&std::isfinite(c)&&a>0.f&&c>0.f) {m.armSegments[s][0]=a;m.armSegments[s][1]=c;}
				}
			}
			int knee=FindBody(b,n,leg[s][0]),foot=FindBody(b,n,leg[s][1]);
			if(pelvis>=0&&knee>=0&&foot>=0)
			{
				float length=Len(BodyCenter(b[pelvis].rb)-BodyCenter(b[knee].rb))+Len(BodyCenter(b[knee].rb)-BodyCenter(b[foot].rb));
				if(std::isfinite(length)&&length>0.f) m.legRest[s]=length;
				int thigh=FindBody(b,n,s?"Bip01 R Thigh":"Bip01 L Thigh");
				if(thigh>=0)
				{
					float a=Len(BodyCenter(b[thigh].rb)-BodyCenter(b[knee].rb)),c=Len(BodyCenter(b[knee].rb)-BodyCenter(b[foot].rb));
					if(std::isfinite(a)&&std::isfinite(c)&&a>0.f&&c>0.f) {m.legSegments[s][0]=a;m.legSegments[s][1]=c;}
				}
			}
		}
		if(m.legRest[0]>0.f&&m.legRest[1]>0.f) m.bodyScale=0.5f*(m.legRest[0]+m.legRest[1]);
	}

	// Un pied etendu suffit pendant la course ; un bassin bas sur les deux jambes
	// ou un tronc incline ne doit pas recevoir un controleur de marche.
	bool StandingGeometry(float leftHeight,float rightHeight,float leftLength,float rightLength,float spineZ)
	{
		if(!(leftLength>0.f&&rightLength>0.f)||!std::isfinite(leftHeight+rightHeight+leftLength+rightLength+spineZ)) return false;
		float a=leftHeight/leftLength,b=rightHeight/rightLength;
		return spineZ>=0.76f&&fmaxf(a,b)>=0.75f&&fminf(a,b)>=0.10f&&fmaxf(a,b)<=1.25f;
	}
	bool AirborneAtImpact(float verticalSpeed,float bodyHeight,float gravity)
	{
		return std::isfinite(verticalSpeed)&&bodyHeight>0.f&&gravity>0.f&&
			fabsf(verticalSpeed)>0.65f*sqrtf(bodyHeight*gravity);
	}

	// Photographie la pose du corps (celle que l'animation lui donnait au moment ou le ragdoll de mort demarre),
	// et pour un humain debout les mesures de son equilibre. Renvoie false s'il n'est pas debout (assis, couche,
	// deja a terre) : pas d'agonie debout.
	bool CapturePoseFromBodies(MuscleTask& m,const Body* b,int n)
	{
		m.standingPose=false;
		CaptureLimbLengths(m,b,n);
		for (int k = 0; k < n; ++k)
			m.pose[k] = b[k].parent >= 0 ? Mul(Tr(RotOf(b[b[k].parent].rb)), RotOf(b[k].rb)) : RotOf(b[k].rb);
		m.poseCount = n;
		m.poseSignature = BodySignature(b,n);
		m.hasPose = n > 1;
		m.h0 = 0.f;
		if (!IsHumanoid(b, n)) return m.standingPose=m.hasPose && (!(g_cfg.adaptiveDeaths||(g_cfg.creatureSupport&&g_cfg.terrainAware)) || CaptureCreatureProfile(m,b,n));

		int pelvis = FindBody(b, n, "Bip01 Pelvis"), chest = ChestOf(b, n), head = FindBody(b, n, "Bip01 Head");
		int fl = FindBody(b, n, "Bip01 L Foot"), fr = FindBody(b, n, "Bip01 R Foot"), cl = FindBody(b, n, "Bip01 L Calf");
		if (pelvis < 0 || chest < 0 || fl < 0 || fr < 0 || cl < 0) return false;
		V3 pl = BodyCenter(b[pelvis].rb), a = BodyCenter(b[fl].rb), c = BodyCenter(b[fr].rb), kn = BodyCenter(b[cl].rb);
		float low = a.z < c.z ? a.z : c.z;
		float h = pl.z - low;
		float leg = Len(pl - kn) + Len(kn - a);
		V3 spine=Norm(BodyCenter(b[chest].rb)-pl);
		float heading=m.ref?At<float>(m.ref,refr::kRot+8):0.f;
		V3 forward=std::isfinite(heading)?V3{sinf(heading),cosf(heading),0.f}:V3{0,1,0};
		// Garder un repere anatomique meme si le personnage est deja couche.
		if(g_cfg.adaptiveDeaths)
		{
			int ls=FindBody(b,n,"Bip01 L UpperArm"),rs=FindBody(b,n,"Bip01 R UpperArm");
			if(ls>=0&&rs>=0)
			{
				V3 anterior=Norm(Cross(spine,Norm(BodyCenter(b[rs].rb)-BodyCenter(b[ls].rb))));
				if(Len(anterior)>0.5f)
				{
					if(spine.z>0.76f&&Dot(anterior,forward)<0.f) anterior=anterior*-1.f;
					forward=anterior;
				}
			}
		}
		if(head>=0) m.headFwd=ToLocal(b[head].rb,forward);
		m.chestForwardLocal=ToLocal(b[chest].rb,forward);
		bool standing=g_cfg.adaptiveDeaths?StandingGeometry(pl.z-a.z,pl.z-c.z,m.legRest[0],m.legRest[1],spine.z):
			leg>0.f&&h>=0.75f*leg&&spine.z>=0.76f;
		if(!standing) return false;
		m.h0=h;m.groundZ=low;
		V3 d=a-c;d.z=0.f;
		m.stanceWidth=Len(d);
		m.standingPose=true;
		return true;
	}

	bool CapturePose(MuscleTask& m)
	{
		Body b[kMaxBodies]; int n=CollectBodies(m.ref,b);
		return CapturePoseFromBodies(m,b,n);
	}
	// Le snapshot ne conserve aucun pointeur d'os. La signature est revalidee avant application.
	bool CopyCapturedPose(MuscleTask& dst,const MuscleTask& src)
	{
		dst.hasPose=src.hasPose; dst.standingPose=src.standingPose; dst.poseCount=src.poseCount; dst.poseSignature=src.poseSignature;
		memcpy(dst.pose,src.pose,sizeof(dst.pose));
		dst.h0=src.h0; dst.groundZ=src.groundZ; dst.stanceWidth=src.stanceWidth;
		dst.headFwd=src.headFwd; dst.chestForwardLocal=src.chestForwardLocal;
		dst.creatureFeetCount=src.creatureFeetCount; dst.creatureHeight=src.creatureHeight;
		dst.bodyScale=src.bodyScale;dst.geometrySignature=src.geometrySignature;
		memcpy(dst.armReach,src.armReach,sizeof(dst.armReach));
		memcpy(dst.legRest,src.legRest,sizeof(dst.legRest));
		memcpy(dst.armSegments,src.armSegments,sizeof(dst.armSegments));
		memcpy(dst.legSegments,src.legSegments,sizeof(dst.legSegments));
		memcpy(dst.creatureFeet,src.creatureFeet,sizeof(dst.creatureFeet));
		return dst.standingPose;
	}

	// Priorite aux morts confirmees. Ne jamais interrompre une mort active
	// pour faire place a une autre ; un feedback vivant est moins prioritaire.
	MuscleTask* SelectMuscleSlot(MuscleTask* tasks,int count,int limit,UInt32 id,void* target,bool dying,bool recovery,DWORD now)
	{
		if(!id||!target||limit<=0) return nullptr;
		MuscleTask *empty=nullptr,*living=nullptr;
		int active=0;
		for(int k=0;k<count;++k)
		{
			MuscleTask& m=tasks[k];
			if(!m.refID) {if(!empty) empty=&m;continue;}
			++active;
			if(m.refID==id)
			{
				if(m.ref==target&&(m.dying||(!dying&&!recovery))) return nullptr;
				return &m;
			}
			if(!m.dying&&(!living||now-m.start>now-living->start)) living=&m;
		}
		if(active<limit&&empty) return empty;
		return dying&&active==limit?living:nullptr;
	}
	// Le moteur reste proprietaire du retour a l'animation. Ne jamais continuer
	// un ancien controleur de chute lorsque knockedState est revenu a zero.
	enum class LiveGate { Stop, Wait, Drive };
	LiveGate LivingGate(MuscleTask& m,SInt32 knocked)
	{
		if(knocked<0||knocked>=3) return LiveGate::Stop;
		if(m.nativeTask) return knocked==0?LiveGate::Drive:LiveGate::Stop;
		if(knocked==1||knocked==2)
		{
			m.observedKnockdown=true;
			m.liveBalance=false;m.death.upTime=0.f;m.stepFoot=-1;m.stepAnchor={};
			return LiveGate::Drive;
		}
		if(m.observedKnockdown) return LiveGate::Stop;
		return m.needsKnockdown?LiveGate::Wait:LiveGate::Drive;
	}
	float LivingEnvelope(float age,float duration)
	{
		if(!std::isfinite(age)||!std::isfinite(duration)||age<0.f||!(duration>0.f)||age>=duration) return 0.f;
		float ramp=Unit(age/fminf(0.10f,0.25f*duration));
		float release=Unit((duration-age)/fminf(0.30f,0.40f*duration));
		float u=fminf(ramp,release);
		return u*u*(3.f-2.f*u);
	}
	MuscleTask* StartMuscles(void* target, bool dying, V3 fallDir, const DeathStyle* death, bool waitDynamic = false, bool forRecovery = false,const MuscleTask* prePose=nullptr)
	{
		if(!g_cfg.muscles||(dying?!g_cfg.musclesOnDeath:!g_cfg.musclesOnKnockdown)||(!dying&&!g_cfg.livingReactions)) return nullptr;
		if (At<UInt8>(target, form::kTypeID) == form::kType_Creature && !g_cfg.creatureMuscles) return nullptr;
		MuscleTask* slot=SelectMuscleSlot(g_muscles,kMaxMuscles,g_cfg.maxActiveRagdolls,RefID(target),target,dying,forRecovery,ReactionNow());
		if(!slot) return nullptr; // au plafond, les morts suivantes restent en ragdoll natif
		fallDir.z = 0.f;
		DeathStyle ds = death ? *death : DeathStyle{};
		if (!dying)
		{
			ds.balance=!forRecovery&&KnockedState(target)==0&&g_cfg.livingBalance&&g_cfg.livingReactions&&!ds.explosion&&!ds.element;
			ds.upTime = ds.balance ? 0.65f : 0.f;
			ds.writhe = ds.grab = ds.limp = ds.headWound = false;
		}
		if (dying && ds.limp && !ds.element)
		{
			if (g_cfg.verbose) Log("Muscles de %08X : aucun (tir a la tete, s'effondre net)", RefID(target));
			return nullptr;
		}
		// mort : agonie debout (balance), puis chute, puis au sol (writhe)
		float duration = dying ? ds.upTime + g_cfg.muscleDeathTime + (ds.writhe ? g_cfg.writheTime : 0.f) : g_cfg.muscleTime;
		if (ds.element == kElem_Fire && g_cfg.burnDeathTime > duration) duration = g_cfg.burnDeathTime;
		if (ds.element == kElem_Shock && g_cfg.shockTime > duration) duration = g_cfg.shockTime;
		if (ds.explosion && g_cfg.flyTime + 0.5f > duration) duration = g_cfg.flyTime + 0.5f;
		*slot = {RefID(target), target, ReactionNow(), ReactionNow(), duration, dying, Norm(fallDir), 0.f, ds};
		slot->stepFoot=-1;
		if(++g_nextTaskSerial==0) ++g_nextTaskSerial;
		slot->taskSerial=g_nextTaskSerial;
		slot->observedKnockdown=!dying&&KnockedState(target)>0;
		slot->needsKnockdown=!dying&&(forRecovery||slot->observedKnockdown);
		slot->hasPose=false;
		slot->fallTime = g_cfg.muscleDeathTime;
		for (int s = 0; s < 2; ++s)
		{
			slot->legPower[s] = ds.hitLeg == s + 1 ? g_cfg.woundedLimb : 1.f;
			slot->armPower[s] = ds.hitArm == s + 1 ? g_cfg.woundedLimb : 1.f;
		}
		bool wantPose=ds.balance||(dying&&g_cfg.pose&&!ds.limp&&!ds.explosion&&!ds.element)||(!dying&&(waitDynamic||prePose||g_cfg.recoveryAssist));
		bool poseOk=wantPose&&(prePose?CopyCapturedPose(*slot,*prePose):CapturePose(*slot));
		if (ds.balance && (!poseOk || (!dying && slot->h0 <= 0.f)))
		{
			// pas debout au moment de mourir (assis, couche, deja a terre) : il tombe sans agonie debout
			if (dying) slot->duration -= slot->death.upTime;
			slot->death.upTime = 0.f;
			slot->death.balance = ds.balance = false;
		}
		slot->liveBalance = !dying && slot->death.balance;
		slot->livePose=!dying&&poseOk&&(waitDynamic||prePose)&&!forRecovery;
		slot->recovery = !dying && poseOk && slot->h0 > 0.f && g_cfg.recoveryAssist;
		slot->awaitDynamic = !dying && waitDynamic;
		if (slot->recovery && slot->duration < 2.5f) slot->duration = 2.5f;
		if (slot->liveBalance && slot->duration < slot->death.upTime + 0.35f) slot->duration = slot->death.upTime + 0.35f;
		if (g_cfg.verbose)
			Log("Muscles de %08X : debut (%s%s%s%s%s%s%s%s), %.1f s", slot->refID, dying ? "mort" : "chute",
				ds.balance ? (dying ? ", agonie debout" : ", equilibre vivant") : "", ds.writhe ? ", se tord au sol" : "",
				ds.grab ? ", main sur la plaie : " : "", ds.grab ? ds.wound : "",
				ds.element ? ", " : "", ElementName(ds.element), ds.explosion ? ", projete" : "", slot->duration);
		return slot;
	}

	// L'activation native conserve les selections d'os, contraintes et timeout du jeu.
	// Ne force jamais EnableRagdollFeedback : respecter la configuration et le profil de l'acteur.
	bool NativeFeedbackAvailable(void* actorRef,bool activeOnly)
	{
#ifndef RR_TEST
		__try
		{
			if(!IsHighProcess(actorRef)||KnockedState(actorRef)!=0||IsDead(actorRef)) return false;
			void* ctrl=At<void*>(actorRef,actor::kRagdollController);
			return ctrl && At<UInt8>(ctrl,nativephysics::kFeedbackAvailable) &&
				At<UInt8>(ctrl,nativephysics::kFeedbackEnabled) &&
				(!activeOnly || At<UInt8>(ctrl,nativephysics::kFeedbackActive));
		}
		__except(EXCEPTION_EXECUTE_HANDLER) { return false; }
#else
		(void)actorRef; (void)activeOnly; return false;
#endif
	}
	bool ActivateNativeFeedback(void* actorRef)
	{
#ifndef RR_TEST
		__try
		{
			if (!IsHighProcess(actorRef) || KnockedState(actorRef) != 0 || IsDead(actorRef)) return false;
			void* ctrl = At<void*>(actorRef,actor::kRagdollController);
			if (!ctrl || !At<UInt8>(ctrl,nativephysics::kFeedbackAvailable) ||
				!At<UInt8>(ctrl,nativephysics::kFeedbackEnabled)) return false;
			if (!At<UInt8>(ctrl,nativephysics::kFeedbackActive))
				((void(__thiscall*)(void*,bool))nativephysics::kSetFeedbackActive)(ctrl,true);
			return At<UInt8>(ctrl,nativephysics::kFeedbackActive) != 0;
		}
		__except(EXCEPTION_EXECUTE_HANDLER)
		{
			Log("ERREUR : activation native du feedback %08X",GetExceptionCode());
			return false;
		}
#else
		(void)actorRef; return false;
#endif
	}
	bool RequestLiveFeedback(void* actorRef,V3 dir,const DeathStyle& ds)
	{
		// OnHit ne fait pas muter le monde : photographie la pose, puis activation differee.
		if (!NativeFeedbackAvailable(actorRef,false)) return false;
		MuscleTask* task=StartMuscles(actorRef,false,dir,&ds,true);
		if(!task) return false;
		task->nativeTask=true;
		if (g_cfg.verbose) Log("Feedback natif %08X : activation demandee",task->refID);
		return true;
	}

	// Une balle encaissee pendant l'agonie debout, sur l'os i au point p (reaction « shot » d'Euphoria) :
	// - il lui reste moins de forces (fHitWeaken de son temps restant) ;
	// - une jambe touchee ne le porte presque plus (il flanche de ce cote), un bras touche pend ;
	// - une balle dans le tronc lui plie le dos un instant ;
	// - sa main va vers la nouvelle blessure.
	// Renvoie true si le PNJ etait en train de mourir (agonie en cours).
	float HitRemaining(float remaining,float loss,float severity,bool adaptive)
	{
		if(!(remaining>0.f)) return 0.f;
		float scale=adaptive?0.65f+0.70f*Unit(severity):1.f;
		return fminf(remaining,fmaxf(0.05f,remaining*(1.f-Unit(loss*scale))));
	}
	float HitLimbPower(float old,float wounded,float severity,bool adaptive)
	{
		float factor=adaptive?1.f-(1.f-Unit(wounded))*(0.65f+0.35f*Unit(severity)):Unit(wounded);
		return Unit(old)*factor;
	}
	bool AgonyHit(void* target, const Body* b, int n, int i, V3 p,float severity)
	{
		for (MuscleTask& m : g_muscles)
		{
			if (m.refID != RefID(target) || m.ref!=target || !m.dying) continue;
			DWORD now = ReactionNow();
			float age = (now - m.start) / 1000.f;
			bool upright=m.death.balance&&age<m.death.upTime;
			bool adaptive=g_cfg.adaptiveDeaths&&!m.death.element&&!m.death.explosion;
			// Les coups pendant la chute et au sol affaiblissent les membres aussi,
			// mais ne relancent jamais le minuteur de mort.
			if(age<=m.duration&&(upright||adaptive))
			{
				float remaining=upright?m.death.upTime-age:0.f;
				float left=HitRemaining(remaining,g_cfg.hitVitalityLoss,severity,adaptive);
				if(upright)
				{
					float cut=remaining-left;
					m.death.upTime-=cut;m.duration-=cut;
				}
				if(adaptive) {m.reflex.sampled=false;m.reflex.pulse=0.f;m.landing={};m.floorRest.quiet=0.f;}
				const char* nm = b[i].name ? b[i].name : "";
				int side = SideOf(nm);
				const char* what = "tronc : il se plie";
				if (side >= 0 && IsLegBone(nm)) { m.legPower[side]=HitLimbPower(m.legPower[side],g_cfg.woundedLimb,severity,adaptive); what = "jambe : elle flanche"; }
				else if (side >= 0 && IsArmBone(nm)) { m.armPower[side]=HitLimbPower(m.armPower[side],g_cfg.woundedLimb,severity,adaptive); what = "bras : il pend"; }
				else { m.flinchUntil=now+(DWORD)(g_cfg.flinchTime*1000.f); if(strstr(nm,"Head")||strstr(nm,"Neck")) m.death.headWound=true; }

				if (g_cfg.grab && IsHumanoid(b, n) && (m.death.grab || Chance(g_cfg.grabChance)))
				{
					int hand = (side >= 0 && IsArmBone(nm)) ? 1 - side : m.death.grab ? m.death.grabHand : (rand() & 1);
					if (m.armPower[hand] < 0.5f && m.armPower[1 - hand] >= 0.5f) hand = 1 - hand; // la main valide
					m.death.grab = !adaptive||m.armPower[hand]>=0.20f;
					m.death.grabHand = hand;
					snprintf(m.death.wound, sizeof(m.death.wound), "%s", nm);
					m.death.woundLocal = ToLocal(b[i].rb, p - BodyCenter(b[i].rb));
				}
				if (g_cfg.verbose)
					Log("Agonie de %08X : impact (%s, %s), maintien restant %.1f s", m.refID, nm, what, left);
			}
			return true;
		}
		return false;
	}

	// distance horizontale du point p au segment [a, b] ; `closest` = le point du segment le plus proche (z de a)
	float DistToSegmentXY(V3 p, V3 a, V3 b, V3& closest)
	{
		V3 ab = {b.x - a.x, b.y - a.y, 0.f}, ap = {p.x - a.x, p.y - a.y, 0.f};
		float l2 = Dot(ab, ab);
		float t = l2 > 1e-8f ? Dot(ap, ab) / l2 : 0.f;
		t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
		closest = {a.x + ab.x * t, a.y + ab.y * t, a.z};
		V3 d = {p.x - closest.x, p.y - closest.y, 0.f};
		return Len(d);
	}

	// Un pied en l'air ne fait pas partie de la zone d'appui. Si un seul pied porte,
	// l'autre est le seul candidat pour le pas ; sans appui, pas de pas.
	float SupportDistance(V3 cp, const V3* foot, const bool* grounded, V3& closest)
	{
		if (grounded[0] && grounded[1]) return DistToSegmentXY(cp,foot[0],foot[1],closest);
		if (grounded[0]) return DistToSegmentXY(cp,foot[0],foot[0],closest);
		if (grounded[1]) return DistToSegmentXY(cp,foot[1],foot[1],closest);
		closest = cp;
		return 0.f;
	}
	int SwingFoot(V3 cp, const V3* foot, const bool* grounded)
	{
		if (!grounded[0] && !grounded[1]) return -1;
		if (!grounded[0]) return 0;
		if (!grounded[1]) return 1;
		V3 d0 = cp-foot[0], d1 = cp-foot[1];
		d0.z=d1.z=0.f;
		return Len(d0)>Len(d1) ? 0 : 1;
	}

	// rotation (axe x angle, radians) qui amene la direction a sur la direction b, limitee a maxAngle
	V3 TurnTo(V3 a, V3 b, float maxAngle)
	{
		V3 axis = Cross(a, b);
		float s = Len(axis);
		if (s < 1e-5f)
		{
			if (Dot(a,b) >= 0.f || Len(a) < 1e-5f || Len(b) < 1e-5f) return {0,0,0};
			V3 fallback = fabsf(a.z) < 0.9f ? V3{0,0,1} : V3{1,0,0};
			return Norm(Cross(a,fallback)) * (maxAngle < 3.14159265f ? maxAngle : 3.14159265f);
		}
		float angle = atan2f(s, Dot(a, b));
		return axis * ((angle > maxAngle ? maxAngle : angle) / s);
	}

	// inverse d'inertie moyenne (scalaire) : suffisant pour repartir un effort entre deux os
	float InvInertia(UInt8* rb) { V3 i = Load3(rb, hk::kInvInertia); return (i.x + i.y + i.z) / 3.f; }

	void AddVelocity(UInt8* rb,UInt32 offset,V3 delta)
	{
		V3 next=Load3(rb,offset)+delta;
		if(!Finite(next)) return;
		float* v=&At<float>(rb,offset); v[0]=next.x; v[1]=next.y; v[2]=next.z;
	}
	void AddLinVel(UInt8* rb,V3 dv) { AddVelocity(rb,hk::kLinVelocity,dv); }
	void AddAngVel(UInt8* rb,V3 dw) { AddVelocity(rb,hk::kAngVelocity,dw); }

	// Valider les deux destinations avant d'ecrire, afin de ne pas perdre
	// la reaction opposee lorsque l'une des vitesses n'est pas finie.
	bool AddVelocityPair(UInt8* a,UInt8* b,UInt32 offset,V3 da,V3 db)
	{
		if(!a||!b||a==b||!hk::IsDynamic(At<UInt8>(a,hk::kMotionType))||
			!hk::IsDynamic(At<UInt8>(b,hk::kMotionType))||!Finite(da)||!Finite(db)) return false;
		V3 va=Load3(a,offset)+da,vb=Load3(b,offset)+db;
		if(!Finite(va)||!Finite(vb)) return false;
		float* pa=&At<float>(a,offset),*pb=&At<float>(b,offset);
		pa[0]=va.x;pa[1]=va.y;pa[2]=va.z;pb[0]=vb.x;pb[1]=vb.y;pb[2]=vb.z;
		return true;
	}

	// PD implicite : e' = e - dt*(v+dv), dv = dt*(kp*e' - kd*(v+dv)).
	// Le terme d'amortissement ne peut plus inverser la vitesse a lui seul,
	// meme lorsque plusieurs images sont longues. Les forces restent bornees par le MCM.
	V3 ImplicitPD(V3 error,V3 velocity,float kp,float kd,float strength,float dt)
	{
		if(!Finite(error)||!Finite(velocity)||!std::isfinite(kp)||!std::isfinite(kd)||
			!std::isfinite(strength)||!(dt>0.f&&dt<=0.08f)||kp<0.f||kd<0.f||strength<=0.f) return {};
		float a=kp*dt*strength,b=kd*dt*strength+a*dt;
		if(!std::isfinite(a)||!std::isfinite(b)) return {};
		float inv=1.f/(1.f+b);
		V3 result=error*(a*inv)-velocity*(b*inv);
		return Finite(result)?result:V3{0,0,0};
	}
	// Tire l'os `hand` vers target, l'os d'appui `chest` en sens inverse (ressort amorti, PD) : un muscle tire entre
	// deux os, le corps entier n'est pas propulse.
	void PullBody(const Body* b, int hand, int chest, V3 target, float kp, float kd, float maxDv, float strength, float dt)
	{
		if(hand<0||chest<0||hand==chest||!Finite(target)||!(dt>0.f&&dt<=0.08f)||
			!std::isfinite(strength)||strength<=0.f||!std::isfinite(kp)||!std::isfinite(kd)||
			!std::isfinite(maxDv)||kp<0.f||kd<0.f||maxDv<=0.f) return;
		UInt8* h = b[hand].rb;
		UInt8* c = b[chest].rb;
		if(!hk::IsDynamic(At<UInt8>(h,hk::kMotionType))||!hk::IsDynamic(At<UInt8>(c,hk::kMotionType))) return;
		V3 e = target - BodyCenter(h);
		V3 vrel = Load3(h, hk::kLinVelocity) - Load3(c, hk::kLinVelocity);
		// pas de calcul trop long (jeu qui rame) : le ressort ne doit pas depasser sa cible ni inverser la vitesse
		float kpdt = kp * dt * dt > 1.f ? 1.f / dt : kp * dt;
		float kddt = kd * dt > 1.f ? 1.f : kd * dt;
		V3 dv=g_cfg.adaptiveDeaths?ImplicitPD(e,vrel,kp,kd,strength,dt):(e*kpdt-vrel*kddt)*strength;
		float l = Len(dv);
		maxDv *= dt * 60.f;
		if (l > maxDv) dv = dv * (maxDv / l);
		float imh = At<float>(h, hk::kInvMass), imc = At<float>(c, hk::kInvMass);
		if(!(imh>0.f&&imc>0.f)||!std::isfinite(imh+imc)||!Finite(dv)) return;
		V3 J = dv * (1.f / (imh + imc)); // impulsion qui change la vitesse relative de dv
		AddVelocityPair(h,c,hk::kLinVelocity,J*imh,J*-imc);
	}

	void PullHand(const Body* b, int hand, int chest, V3 target, float strength, float dt)
	{
		PullBody(b, hand, chest, target, g_cfg.armPull, g_cfg.armDamping, g_cfg.armMaxDv, strength, dt);
	}

	// La vitesse de correction d'un petit membre doit rester proportionnee a sa
	// longueur et a la gravite. Ne jamais depasser le plafond choisi dans le MCM.
	float LimbSpeedLimit(float configured,float length,float gravity)
	{
		if(!(configured>0.f)||!std::isfinite(configured)) return 0.f;
		if(!(length>0.f&&gravity>0.f)||!std::isfinite(length*gravity)) return configured;
		return fminf(configured,1.15f*sqrtf(length*gravity));
	}
	void PullAdaptiveLimb(const Body* b,int limb,int root,V3 target,float strength,float dt,float length)
	{
		float gravity=Len(GravityOf(b[root].rb));
		PullBody(b,limb,root,target,g_cfg.armPull,g_cfg.armDamping,LimbSpeedLimit(g_cfg.armMaxDv,length,gravity),strength,dt);
	}

	// Couple interne : utiliser le tenseur d'inertie complet dans le monde, pas sa moyenne.
	V3 WorldInvInertia(UInt8* rb, V3 impulse)
	{
		V3 local = ToLocal(rb, impulse), d = Load3(rb, hk::kInvInertia);
		return ToWorld(rb, V3{local.x * d.x, local.y * d.y, local.z * d.z});
	}

	bool ApplyRelativeAngularChange(UInt8* child, UInt8* parent, V3 dw)
	{
		if(!child||!parent||child==parent||!Finite(dw)||
			!hk::IsDynamic(At<UInt8>(child,hk::kMotionType))||!hk::IsDynamic(At<UInt8>(parent,hk::kMotionType))) return false;
		if(Dot(dw,dw)<1e-12f) return true; // effort negligeable, inutile de resoudre le tenseur
		V3 ic=Load3(child,hk::kInvInertia),ip=Load3(parent,hk::kInvInertia);
		if(!Finite(ic)||!Finite(ip)||ic.x<0.f||ic.y<0.f||ic.z<0.f||ip.x<0.f||ip.y<0.f||ip.z<0.f) return false;
		const V3 axes[3] = {{1,0,0}, {0,1,0}, {0,0,1}};
		M3 sum;
		float scale = 0.f;
		for (int k = 0; k < 3; ++k)
		{
			sum.c[k] = WorldInvInertia(child, axes[k]) + WorldInvInertia(parent, axes[k]);
			float l = Len(sum.c[k]);
			if (l > scale) scale = l;
		}
		if (!std::isfinite(scale) || scale <= 0.f) return false;
		for (int k = 0; k < 3; ++k) sum.c[k] = sum.c[k] * (1.f / scale);
		V3 a = sum.c[0], b = sum.c[1], c = sum.c[2];
		float det = Dot(a, Cross(b,c));
		if (!std::isfinite(det) || det < 1e-7f) return false;
		V3 J = V3{Dot(dw,Cross(b,c)), Dot(dw,Cross(c,a)), Dot(dw,Cross(a,b))} * (1.f / (det * scale));
		V3 dc = WorldInvInertia(child,J), dp = WorldInvInertia(parent,J);
		if (!std::isfinite(Len(dc)) || !std::isfinite(Len(dp))) return false;
		return AddVelocityPair(child,parent,hk::kAngVelocity,dc,dp*-1.f);
	}

	// Muscle d'une articulation : ramene l'os ck vers la rotation `pose` par rapport a son parent cp (ressort amorti
	// kp, kd), plus une rotation voulue en plus (`extra`, axe x angle, monde). L'effort est partage entre les deux os
	// selon leur inertie : la rotation relative change de dw, rien ne tourne « tout seul ».
	void JointMuscle(UInt8* ck, UInt8* cp, const M3& pose, V3 extra, float kp, float kd, float maxDw, float dt)
	{
		if(!ck||!cp||!(dt>0.f&&dt<=0.08f)||!Finite(extra)||!std::isfinite(kp)||!std::isfinite(kd)||!std::isfinite(maxDw)||kp<0.f||kd<0.f||maxDw<=0.f) return;
		float ik = InvInertia(ck), ip = InvInertia(cp);
		if (ik + ip <= 0.f) return;
		M3 want = Mul(RotOf(cp), pose);                               // ou l'os devrait etre (monde)
		V3 e = RotVec(Mul(want, Tr(RotOf(ck)))) + extra;              // rotation qui l'y amene
		V3 wrel = Load3(ck, hk::kAngVelocity) - Load3(cp, hk::kAngVelocity);
		float kpdt = kp * dt * dt > 1.f ? 1.f / dt : kp * dt;
		float kddt = kd * dt > 1.f ? 1.f : kd * dt;
		V3 dw=g_cfg.adaptiveDeaths?ImplicitPD(e,wrel,kp,kd,1.f,dt):e*kpdt-wrel*kddt;
		float l=Len(dw);
		// Les limites sont historiques a 60 FPS : appliquer la meme limite par seconde.
		maxDw *= dt * 60.f;
		if (l > maxDw) dw = dw * (maxDw / l);
		ApplyRelativeAngularChange(ck, cp, dw);
	}

	bool Dyn(const Body* b, int k) { return k >= 0 && hk::IsDynamic(At<UInt8>(b[k].rb, hk::kMotionType)); }
	float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

	// Ne garde que les corps de l'environnement dans le meme monde. Ni le propre squelette
	// ni les autres acteurs / phantoms ne peuvent servir d'appui.
	bool IsSupportSurface(const Body* b, int n, const UInt8* source, const UInt8* other)
	{
		if (!source || !other || source == other || At<UInt8>(other, hk::kCollisionType) != 1) return false;
		void* world = At<void*>(source, hkworld::kWorldOfObject);
		if (!world || At<void*>(other, hkworld::kWorldOfObject) != world) return false;
		for (int k = 0; k < n; ++k)
			if (b[k].rb == other) return false;
		switch (At<UInt8>(other, hk::kLayerType) & 0x7F)
		{
		case 1: case 2: case 3: case 4: case 9: case 10: case 13: case 17:
			return true; // statique, anim statique, transparent, clutter, arbres, props, terrain, sol
		default: return false;
		}
	}

	// Liste de contacts (pas les contraintes du squelette) : JIP NiNode::GetContactObjects.
	// Ce n'est pas encore une mesure de la normale ou de la force de contact.
	bool HasSupportContact(const Body* b, int n, const UInt8* foot)
	{
		__try
		{
			const UInt8* arr = At<const UInt8*>(foot, hk::kContactsArr);
			UInt16 count = At<UInt16>(foot, hk::kContactsSize);
			UInt16 cap = At<UInt16>(foot, hk::kContactsCap);
			if (!arr || count > cap || count > 128) return false;
			for (UInt16 k = 0; k < count; ++k)
				if (IsSupportSurface(b, n, foot, At<UInt8*>(arr + k * hk::kContactStride, hk::kContactBody)))
					return true;
			return false;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return false;
		}
	}

	// Classer une region plausible via le ralentissement vertical d'un os bas.
	// Ni normale, ni point de contact, ni impulsion externe synthetique.
	LandingRegion LandingBoneRegion(const char* name)
	{
		if(!name) return LandingRegion::None;
		if(strstr(name,"Head")||strstr(name,"Neck")) return LandingRegion::Head;
		int side=SideOf(name);
		if(side>=0&&IsArmBone(name)) return side?LandingRegion::RightArm:LandingRegion::LeftArm;
		if(side>=0&&IsLegBone(name)) return side?LandingRegion::RightLeg:LandingRegion::LeftLeg;
		if(strstr(name,"Pelvis")||strstr(name,"Spine")||strstr(name,"Chest")) return LandingRegion::Torso;
		return LandingRegion::None;
	}
	float LandingImpulseScore(float previousVz,float currentVz,float gravityZ,float dt,float gap,float h,float scale)
	{
		if(!std::isfinite(previousVz)||!std::isfinite(currentVz)||!std::isfinite(gravityZ)||
			!std::isfinite(gap)||!std::isfinite(h)||!std::isfinite(scale)||!(dt>0.f&&dt<=0.08f&&h>0.f&&scale>0.f)||
			gap<0.f||gap>0.25f*h||previousVz>=-0.22f*scale) return 0.f;
		float excess=currentVz-previousVz-gravityZ*dt;
		if(!std::isfinite(excess)||excess<=0.18f*scale) return 0.f;
		return Unit(excess/scale)*(1.f-0.5f*Unit(gap/(0.25f*h)));
	}
	struct LandingMotion
	{
		float height,low,speed,spin,peakSpeed,peakSpin,vz;
		bool valid;
	};
	LandingMotion MeasureLandingMotion(const Body* b,int n,int chest,V3 comVelocity)
	{
		LandingMotion a={};
		if(n<=0||n>kMaxBodies||chest<0||chest>=n||!Dyn(b,chest)||!Finite(comVelocity)) return a;
		V3 center=BodyCenter(b[chest].rb);
		if(!Finite(center)) return a;
		a.low=center.z;
		a.speed=Len(V3{comVelocity.x,comVelocity.y,0.f});a.vz=comVelocity.z;
		a.spin=Len(Load3(b[chest].rb,hk::kAngVelocity));
		if(!std::isfinite(a.speed)||!std::isfinite(a.spin)) return {};
		for(int k=0;k<n;++k)
		{
			if(!Dyn(b,k)) continue;
			V3 p=BodyCenter(b[k].rb);
			float speed=Len(Load3(b[k].rb,hk::kLinVelocity)),spin=Len(Load3(b[k].rb,hk::kAngVelocity));
			if(!Finite(p)||!std::isfinite(speed)||!std::isfinite(spin)) return {};
			a.low=fminf(a.low,p.z);a.peakSpeed=fmaxf(a.peakSpeed,speed);a.peakSpin=fmaxf(a.peakSpin,spin);
		}
		a.height=center.z-a.low;a.valid=std::isfinite(a.height);return a;
	}
	void RememberLanding(LandingContact& contact,const Body* b,int n,UInt32 signature,V3 comVelocity)
	{
		if(n<=0||n>kMaxBodies||!Finite(comVelocity)) {contact={};return;}
		if(contact.signature!=signature) {contact={};contact.signature=signature;}
		for(int k=0;k<n;++k)
		{
			bool dynamic=Dyn(b,k);
			float vz=dynamic?Load3(b[k].rb,hk::kLinVelocity).z:0.f;
			contact.sampled[k]=dynamic&&std::isfinite(vz);
			contact.previousVz[k]=contact.sampled[k]?vz:0.f;
		}
		for(int k=n;k<kMaxBodies;++k) contact.sampled[k]=false;
		contact.previousComVz=comVelocity.z;contact.comSampled=true;
	}
	float LandingRollDemand(const LandingMotion& a,float h,float g,bool evidence)
	{
		if(!a.valid||!evidence||!std::isfinite(h)||!std::isfinite(g)||!(h>0.f&&g>0.f)) return 0.f;
		float scale=sqrtf(h*g),t0=sqrtf(h/g);
		if(a.height>=0.60f*h||fabsf(a.vz)>0.40f*scale) return 0.f;
		float slide=Unit((a.speed/scale-0.20f)/0.60f);
		float spin=Unit((a.spin*t0-0.80f)/2.f);
		return fmaxf(slide,spin);
	}
	void ObserveLanding(LandingContact& c,const Body* b,int n,UInt32 signature,const LandingMotion& a,
		V3 gravity,float h,float dt,bool nativeSupport,bool requireNative)
	{
		float g=Len(gravity);
		if(!a.valid||n<=0||n>kMaxBodies||!std::isfinite(h)||!std::isfinite(g)||
			!(h>0.f&&g>0.f&&dt>0.f&&dt<=0.08f)||gravity.z>=-0.5f*g)
		{c={};return;}
		if(c.signature!=signature) {c={};c.signature=signature;}
		c.pulse=fmaxf(0.f,c.pulse-dt/0.28f);c.recent=fmaxf(0.f,c.recent-dt);
		if(c.pulse<=0.f) c.region=LandingRegion::None;
		float scale=sqrtf(h*g);
		float delta=a.vz-c.previousComVz;
		bool braking=c.comSampled&&c.previousComVz<-0.12f*scale&&delta-gravity.z*dt>0.045f*scale;
		bool stable=c.comSampled&&fabsf(delta)/dt<0.65f*g;
		float best=0.f;LandingRegion region=LandingRegion::None;
		if(c.comSampled&&c.previousComVz<-0.12f*scale&&(braking||requireNative))
		{
			for(int k=0;k<n;++k)
			{
				if(!c.sampled[k]||!Dyn(b,k)) continue;
				LandingRegion type=LandingBoneRegion(b[k].name);
				if(type==LandingRegion::None) continue;
				float score=LandingImpulseScore(c.previousVz[k],Load3(b[k].rb,hk::kLinVelocity).z,gravity.z,dt,
					BodyCenter(b[k].rb).z-a.low,h,scale);
				if(score<=best) continue;
				if(requireNative&&!HasSupportContact(b,n,b[k].rb)) continue;
				best=score;region=type;
			}
		}
		if(region!=LandingRegion::None)
		{
			c.recent=0.45f;
			float pulse=Unit(0.30f+best);
			if(pulse>=c.pulse) {c.region=region;c.pulse=pulse;}
		}
		bool evidence=requireNative?(nativeSupport||region!=LandingRegion::None):(stable||c.recent>0.f);
		float target=LandingRollDemand(a,h,g,evidence);
		if(a.vz>0.40f*scale) c.roll=0.f; // vrai rebond montant
		else c.roll=Unit(c.roll+(target-c.roll)*(1.f-expf(-12.f*dt)));
	}
	float LandingJointScale(const LandingContact& c,LandingRegion region)
	{
		float local=c.region!=LandingRegion::None&&c.region==region?0.55f*Unit(c.pulse):0.f;
		return (1.f-local)*(1.f-0.35f*Unit(c.roll));
	}
	float GroundResidualWeight(GroundRest& rest,float elapsed,float duration,float dt,bool active,bool quiet)
	{
		if(!std::isfinite(elapsed)||!std::isfinite(duration)||!std::isfinite(dt)||
			elapsed<0.f||duration<=0.f||elapsed>=duration) return 0.f;
		rest.quiet=active&&quiet?fminf(0.5f,rest.quiet+fmaxf(0.f,dt)):0.f;
		if(!rest.releasing&&elapsed>=0.65f*duration&&rest.quiet>=0.35f)
		{rest.releasing=true;rest.releaseAt=elapsed;}
		float u=Unit(elapsed/duration);
		float weight=1.f-u*u*(3.f-2.f*u);
		if(rest.releasing)
		{
			float v=Unit((elapsed-rest.releaseAt)/0.25f);
			weight*=1.f-v*v*(3.f-2.f*v);
		}
		return Unit(weight);
	}

	// Raycast vertical dans les unites Havok. Structure et appel repris de JIP LN NVSE
	// internal/jip_core.cpp (RayCastData/_GetRayCastObject, GPL-3), avec le groupe du pied.
	// Refuse un hit inconnu, un acteur ou le propre corps ; aucun changement du monde physique.
	// Experimental : le filtre et la validite du cdBody doivent etre confirmes dans FalloutNV.exe.
	struct PerfCounters
	{
		unsigned rays=0,updates=0,frames=0,maxActors=0;
		unsigned psiAdvance=0,psiWait=0,psiReset=0,gapSkips=0,predictionSkipped=0;
		float psiSeconds=0.f,psiMax=0.f;
		double ms=0.0, peak=0.0;
		DWORD started=0;
	} g_perf;
	// Budget uniquement pour les predictions facultatives, jamais pour la
	// confirmation d'un appui ou d'un contact. Rotation des acteurs par image.
	unsigned g_predictionBudget=0;
	unsigned PredictionBudget(unsigned actors)
	{
		return actors?actors<=8?actors:8u:0u;
	}
	bool TakePredictionBudget(unsigned& remaining)
	{
		if(!remaining) return false;
		--remaining;return true;
	}
	// Ne pas confondre absence de collision signalee, obstacle filtre et requete invalide.
	// Seul Clear autorise la trajectoire horizontale du pas.
	enum class RayState { Unavailable, Clear, Obstacle, Surface };
	RayState ClassifyRayFraction(float fraction,bool hasBody)
	{
		if(!std::isfinite(fraction)||fraction<0.f||fraction>1.f) return RayState::Unavailable;
		if(fraction==1.f) return hasBody?RayState::Unavailable:RayState::Clear;
		return hasBody?RayState::Surface:RayState::Obstacle;
	}
#ifdef RR_TEST
	using MockRay=RayState(*)(V3,V3,V3&,UInt8**);
	MockRay g_mockRay=nullptr;
#endif
	RayState RaycastEnvironmentState(const Body* b,int n,UInt8* source,V3 a,V3 end,V3& hit,UInt8** hitBody=nullptr)
	{
		if(hitBody) *hitBody=nullptr;
		if(!source||!Finite(a)||!Finite(end)||!std::isfinite(Len(end-a))||Len(end-a)<1e-5f) return RayState::Unavailable;
#ifdef RR_TEST
		(void)b;(void)n;
		return g_mockRay?g_mockRay(a,end,hit,hitBody):RayState::Unavailable;
#else
		__try
		{
			void* tes=*(void**)terrain::kAddr_TES;
			if(!tes||!At<void*>(source,hkworld::kWorldOfObject)) return RayState::Unavailable;
			if(g_cfg.performanceLog) ++g_perf.rays;
			alignas(16) UInt8 ray[terrain::kRaySize]={};
			float* from=&At<float>(ray,terrain::kRayFrom),*to=&At<float>(ray,terrain::kRayTo);
			from[0]=a.x;from[1]=a.y;from[2]=a.z;
			to[0]=end.x;to[1]=end.y;to[2]=end.z;
			At<UInt32>(ray,terrain::kRayFilter)=(UInt32(At<UInt16>(source,hk::kGroup))<<16)|terrain::kProjectileLayer;
			At<float>(ray,terrain::kRayFraction)=1.f;
			At<UInt32>(ray,0x44)=0xFFFFFFFF;At<UInt32>(ray,0x50)=0xFFFFFFFF;
			((void*(__thiscall*)(void*,void*,UInt32))terrain::kAddr_CastRay)(tes,ray,1);
			float fraction=At<float>(ray,terrain::kRayFraction);
			UInt8* cd=At<UInt8*>(ray,terrain::kRayCdBody);
			RayState result=ClassifyRayFraction(fraction,cd!=nullptr);
			if(result!=RayState::Surface) return result;
			for(int k=0;k<8;++k)
			{
				UInt8* parent=At<UInt8*>(cd,hk::kCdBodyParent);
				if(!parent)
				{
					// Un acteur ou un objet inconnu n'est pas un appui, mais bloque tout de meme le passage.
					if(!IsSupportSurface(b,n,source,cd-hk::kCdBody)) return RayState::Obstacle;
					hit=a+(end-a)*fraction;
					if(!Finite(hit)) return RayState::Unavailable;
					if(hitBody) *hitBody=cd-hk::kCdBody;
					return RayState::Surface;
				}
				cd=parent;
			}
			return RayState::Obstacle;
		}
		__except(EXCEPTION_EXECUTE_HANDLER) {return RayState::Unavailable;}
#endif
	}
	bool RaycastEnvironment(const Body* b,int n,UInt8* source,V3 a,V3 end,V3& hit,UInt8** hitBody=nullptr)
	{
		return RaycastEnvironmentState(b,n,source,a,end,hit,hitBody)==RayState::Surface;
	}

	// Courte extrapolation balistique en deux segments. Aucune force n'est
	// ajoutee au corps ; un resultat ne sert qu'a orienter un reflexe de protection.
	bool PredictImpact(const Body* b,int n,UInt8* source,V3 p,V3 v,V3 gravity,float h,V3& hit)
	{
		float g=Len(gravity),speed=Len(v);
		if(!Finite(p)||!Finite(v)||!Finite(gravity)||!(h>0.f&&g>0.f)||
			!std::isfinite(h*g)||!std::isfinite(speed)) return false;
		float t=fminf(0.28f,0.65f*sqrtf(h/g));
		t=fminf(t,0.85f*h/fmaxf(0.001f,speed+0.5f*g*t));
		if(t<0.025f) return false;
		V3 from=p;
		for(int j=1;j<=2;++j)
		{
			float s=t*j*0.5f;V3 to=p+v*s+gravity*(0.5f*s*s),point;
			if(Len(to-from)<1e-5f) continue;
			RayState ray=RaycastEnvironmentState(b,n,source,from,to,point);
			if(ray==RayState::Surface) {if(!Finite(point)) return false;hit=point;return true;}
			if(ray!=RayState::Clear) return false;
			from=to;
		}
		return false;
	}

	bool ProbeSurface(const Body* b, int n, UInt8* source, V3 p, float h0, float& z,UInt8** surface=nullptr)
	{
		if (!(h0 > 0.f)) return false;
		V3 hit;
		if (!RaycastEnvironment(b,n,source,p + V3{0,0,0.45f*h0}, p - V3{0,0,0.65f*h0},hit,surface)) return false;
		z = hit.z;
		return true;
	}

	UInt8* CurrentGripContact(const Body* b,int n,UInt8* hand,UInt8* expected);
	V3 PointVelocity(UInt8* rb,V3 p);
	bool ContactMotionKnown(UInt8* rb);
	struct FloorSample {UInt8* surface; V3 point,velocity;};

	// Le rayon et le contact doivent identifier le meme objet. Mesurer sa
	// vitesse au point d'appui, pas seulement la vitesse de son centre.
	bool ReadFloorSupport(const Body* b,int n,UInt8* foot,float h0,FloorSample& result)
	{
		result={};
		if(!foot||!(h0>0.f)||!std::isfinite(h0)||!HasSupportContact(b,n,foot)) return false;
		V3 p=BodyCenter(foot);float z;UInt8* surface=nullptr;
		if(!Finite(p)||!ProbeSurface(b,n,foot,p,h0,z,&surface)||!std::isfinite(z)||
			z>p.z+0.03f*h0||p.z-z>0.22f*h0) return false;
		UInt8* current=CurrentGripContact(b,n,foot,surface);
		if(!current||!ContactMotionKnown(current)) return false;
		V3 point={p.x,p.y,z},velocity=PointVelocity(current,point);
		if(!Finite(velocity)) return false;
		result={current,point,velocity};return true;
	}
	bool FootHasFloor(const Body* b,int n,UInt8* foot,float h0)
	{
		FloorSample sample;return ReadFloorSupport(b,n,foot,h0,sample);
	}
	// Le support passe ici provient des contacts relus dans cette image.
	bool CaptureStepAnchor(StepAnchor& anchor,UInt8* current,UInt8* destination,V3 start,V3 target)
	{
		anchor={};
		if(!destination||!ContactMotionKnown(destination)||!Finite(start)||!Finite(target)) return false;
		if(At<UInt8>(destination,hk::kMotionType)==hk::kFixed) return true;
		if(current!=destination) return false; // pas vers une plateforme mobile non suivie
		V3 center=BodyCenter(current);
		V3 a=ToLocal(current,start-center),b=ToLocal(current,target-center);
		if(!Finite(a)||!Finite(b)) return false;
		anchor={current,a,b};return true;
	}
	bool ResolveStepAnchor(const StepAnchor& anchor,UInt8* current,float h,V3& start,V3& target)
	{
		if(!anchor.surface) return true;
		if(!current||current!=anchor.surface||!ContactMotionKnown(current)||!(h>0.f)) return false;
		V3 center=BodyCenter(current),a=center+ToWorld(current,anchor.localStart),b=center+ToWorld(current,anchor.localTarget);
		if(!Finite(a)||!Finite(b)||Len(a-start)>0.35f*h||Len(b-target)>0.35f*h) return false;
		start=a;target=b;return true;
	}
	V3 SupportVelocity(const FloorSample* floor,const bool* grounded,const float* load)
	{
		V3 sum={};float total=0.f;
		for(int s=0;s<2;++s) if(grounded[s]&&Finite(floor[s].velocity))
		{
			float w=load?Unit(load[s]):1.f;
			sum=sum+floor[s].velocity*w;total+=w;
		}
		return total>1e-5f&&Finite(sum)?sum*(1.f/total):V3{0,0,0};
	}

	// Cible d'un reflexe de protection : la main s'arrete juste devant une surface accessible.
	// Pas de contrainte de saisie ni de teleportation : le moteur gere encore les collisions.
	bool BraceTarget(V3 shoulder, V3 hit, float reach, V3& target)
	{
		V3 d = hit - shoulder;
		float len = Len(d);
		if (!std::isfinite(len) || !std::isfinite(reach) || reach <= 0.f || len < reach*0.15f || len > reach) return false;
		target = hit - d * (0.06f * reach / len);
		return true;
	}

	// L'adresse cachee n'est jamais dereferencee avant de la retrouver dans les contacts actuels.
	UInt8* CurrentGripContact(const Body* b,int n,UInt8* hand,UInt8* expected)
	{
		if (!expected) return nullptr;
		__try
		{
			const UInt8* arr=At<const UInt8*>(hand,hk::kContactsArr);
			UInt16 count=At<UInt16>(hand,hk::kContactsSize), cap=At<UInt16>(hand,hk::kContactsCap);
			if (!arr || count>cap || count>128) return nullptr;
			for (UInt16 i=0;i<count;++i)
			{
				UInt8* rb=At<UInt8*>(arr+i*hk::kContactStride,hk::kContactBody);
				if (rb==expected && IsSupportSurface(b,n,hand,rb)) return rb;
			}
			return nullptr;
		}
		__except(EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
	}
	bool GripImpulse(V3 error,V3 relativeV,float reach,float mass,float gravity,float dt,V3& J)
	{
		float stretch=Len(error);
		if (!(reach>0.f && mass>0.f && gravity>0.f && dt>0.f) || !std::isfinite(stretch) ||
			!std::isfinite(Len(relativeV)) || stretch>0.22f*reach) return false;
		V3 force=(error*65.f-relativeV*12.f)*mass;
		float limit=mass*gravity*3.f, mag=Len(force);
		if (!std::isfinite(mag) || mag>limit*2.5f) return false; // lache si surcharge, pas de colle infinie
		if (mag>limit) force=force*(limit/mag);
		J=force*dt;
		return true;
	}
	// Contrainte virtuelle de vitesse au point : masse effective incluant les inerties.
	// Aucun objet Havok persistant, les deux corps recoivent des impulsions opposees.
	V3 PointVelocity(UInt8* rb,V3 p)
	{
		if(At<UInt8>(rb,hk::kMotionType)==hk::kFixed) return {};
		return Load3(rb,hk::kLinVelocity)+Cross(Load3(rb,hk::kAngVelocity),p-BodyCenter(rb));
	}
	bool ContactMotionKnown(UInt8* rb)
	{
		if(!rb) return false;
		UInt8 t=At<UInt8>(rb,hk::kMotionType);
		return hk::IsDynamic(t)||t==hk::kFixed||t==hk::kKeyframed;
	}
	V3 PointInvMass(UInt8* rb,V3 p,V3 axis)
	{
		if(!hk::IsDynamic(At<UInt8>(rb,hk::kMotionType))) return {0,0,0};
		V3 r=p-BodyCenter(rb);
		return axis*At<float>(rb,hk::kInvMass)+Cross(WorldInvInertia(rb,Cross(r,axis)),r);
	}
	bool SolvePointGrip(UInt8* hand,UInt8* other,V3 point,V3 error,float reach,float dt,V3& J)
	{
		if(!hand||!other||hand==other||!hk::IsDynamic(At<UInt8>(hand,hk::kMotionType))||!ContactMotionKnown(other)||!Finite(point)||!(dt>0.f&&dt<=0.05f)) return false;
		float mass=MassOf(hand),g=Len(GravityOf(hand)); V3 gate;
		V3 rel=PointVelocity(hand,point)-PointVelocity(other,point);
		if(!GripImpulse(error,rel,reach,mass,g,dt,gate)) return false;
		V3 axis[3]={{1,0,0},{0,1,0},{0,0,1}},k[3];
		float scale=0.f;
		for(int i=0;i<3;++i)
		{
			k[i]=PointInvMass(hand,point,axis[i])+PointInvMass(other,point,axis[i]);
			float l=Len(k[i]); if(l>scale) scale=l;
		}
		if(!(scale>0.f)||!std::isfinite(scale)) return false;
		for(int i=0;i<3;++i) k[i]=k[i]*(1.f/scale);
		float det=Dot(k[0],Cross(k[1],k[2]));
		if(!std::isfinite(det)||det<1e-7f) return false;
		V3 wanted=(error*14.f-rel)*Clamp(dt*12.f,0.f,1.f);
		J=V3{Dot(wanted,Cross(k[1],k[2])),Dot(wanted,Cross(k[2],k[0])),Dot(wanted,Cross(k[0],k[1]))}*(1.f/(det*scale));
		float cap=mass*g*3.f*dt,l=Len(J);
		if(!std::isfinite(l)||!(cap>0.f)) return false;
		if(l>cap) J=J*(cap/l);
		return Finite(J);
	}

	void ReleaseGrip(GripState& grip,DWORD now)
	{
		grip.other=nullptr;
		grip.cooldown=now+180;
	}
	bool UpdateGrip(MuscleTask& m,const Body* b,int n,int hand,int s,V3 shoulder,float dt,DWORD now)
	{
		GripState& grip=m.grip[s];
		UInt8* h=b[hand].rb;
		V3 p=BodyCenter(h);
		if (m.armPower[s]<0.35f || m.reach<=0.f) { if(grip.other) ReleaseGrip(grip,now); return false; }
		if (!grip.other)
		{
			if (now<grip.cooldown || !m.braceValid[s]) return false;
			UInt8* other=CurrentGripContact(b,n,h,m.braceObject[s]);
			if (!other || Len(p-m.braceTarget[s])>0.20f*m.reach) return false;
			grip.other=other;
			grip.localAnchor=ToLocal(other,p-BodyCenter(other));
			grip.start=now;
			if (g_cfg.verbose) Log("Main %d de %08X : accroche de contact",s,m.refID);
		}
		UInt8* other=CurrentGripContact(b,n,h,grip.other);
		if (!other || now-grip.start>450) { ReleaseGrip(grip,now); return false; }
		V3 anchor=BodyCenter(other)+ToWorld(other,grip.localAnchor);
		if (Len(anchor-shoulder)>1.10f*m.reach) { ReleaseGrip(grip,now); return false; }
		V3 J,at=(p+anchor)*0.5f;
		if(!SolvePointGrip(h,other,at,anchor-p,m.reach,dt,J))
		{ ReleaseGrip(grip,now); return false; }
		J=J*m.armPower[s];
		// Meme point monde : action/reaction sur un objet mobile.
		if(!ApplyContactPair(h,other,J,at)) {ReleaseGrip(grip,now);return false;}
		return true;
	}

	// Un intervalle inconnu invalide les differences de vitesse et les ancres.
	// Ne pas relancer la duree des gestes au sol ni la reaction de mort.
	void ResetMotionObservations(MuscleTask& m,DWORD now)
	{
		m.reflex=FallReflex{};
		m.landing={};m.floorRest.quiet=0.f;m.floorBlend=0.f;
		m.floor.quiet=m.floor.unstable=0.f;m.floor.sampled=m.floor.active=false;
		m.stepFoot=-1;m.stepAnchor={};m.lastStepEnd=now;m.nextStepProbe=now+120;
		m.airTime=0.f;m.recoveryStable=0.f;
		m.balanceArmSample={};m.balanceArmDemand=0.f;
		m.balanceArmInitialized[0]=m.balanceArmInitialized[1]=false;
		m.creatureProbeTime=0.f;
		memset(m.creatureObservation,0,sizeof(m.creatureObservation));
		m.predictedImpactValid=false;m.nextImpactProbe=0;
		for(int s=0;s<2;++s)
		{
			m.balanceGrounded[s]=false;m.braceValid[s]=false;m.braceObject[s]=nullptr;m.braceCheck[s]=0;
			m.guardInitialized[s]=false;m.floorTargetInitialized[s]=false;
			if(m.grip[s].other) ReleaseGrip(m.grip[s],now);
		}
	}
	float ReadPhysicsDelta(PsiSample& sample,UInt8* rb)
	{
		__try
		{
			void* world=rb?At<void*>(rb,hkworld::kWorldOfObject):nullptr;
			void* sim=world?At<void*>(world,nativephysics::kWorldSimulation):nullptr;
			if(!sim||At<void*>(sim,nativephysics::kSimulationWorld)!=world)
			{sample=PsiSample{};return -1.f;}
			return sample.Advance(world,At<float>(sim,nativephysics::kSimulationPsiTime));
		}
		__except(EXCEPTION_EXECUTE_HANDLER) {sample=PsiSample{};return -1.f;}
	}
	float SamplePhysicsDelta(MuscleTask& m,UInt8* rb)
	{
		float dt=ReadPhysicsDelta(m.psi,rb);
		if(dt<0.f) ResetMotionObservations(m,ReactionNow());
		if(g_cfg.performanceLog)
		{
			if(dt<0.f) ++g_perf.psiReset;
			else if(dt==0.f) ++g_perf.psiWait;
			else {++g_perf.psiAdvance;g_perf.psiSeconds+=dt;g_perf.psiMax=fmaxf(g_perf.psiMax,dt);}
		}
		return dt;
	}

	// Conserve la hauteur du centre du pied au-dessus de la surface ; refuse les marches
	// trop hautes et les vides. Fonction separee pour les tests hors du jeu.
	bool LandingHeight(float footZ, float supportZ, float targetZ, float h0, float& result)
	{
		if (!std::isfinite(footZ) || !std::isfinite(supportZ) || !std::isfinite(targetZ) ||
			!std::isfinite(h0) || h0 <= 0.f) return false;
		float delta = targetZ - supportZ;
		if (delta > 0.30f * h0 || delta < -0.45f * h0) return false;
		result = footZ + delta;
		return std::isfinite(result);
	}

	// Mesure locale du relief autour du point de reception. Une surface trop
	// inclinee, discontinue ou inconnue est refusee. Ce n'est pas un sweep.
	bool LandingPatch(const Body* b,int n,UInt8* source,V3 p,float h,float z,UInt8* expected=nullptr)
	{
		if(!(h>0.f)||!std::isfinite(z)) return false;
		float radius=0.07f*h;
		const V3 offsets[4]={{radius,0,0},{-radius,0,0},{0,radius,0},{0,-radius,0}};
		float heights[4];
		for(int k=0;k<4;++k)
		{
			UInt8* surface=nullptr;
			if(!ProbeSurface(b,n,source,p+offsets[k],h,heights[k],&surface)||
				(expected&&surface!=expected)||fabsf(heights[k]-z)>0.09f*h) return false;
		}
		float sx=(heights[0]-heights[1])/(2.f*radius),sy=(heights[2]-heights[3])/(2.f*radius);
		return std::isfinite(sx*sx+sy*sy)&&sx*sx+sy*sy<=0.85f*0.85f;
	}

	// Cherche une alternative proche si le pas ideal vise le vide.
	// Un rayon horizontal peut detecter un obstacle, mais ne remplace pas un sweep de la jambe.
	bool PlanLanding(const Body* b,int n,UInt8* source,V3 other,V3 start,V3 desired,float h0,V3& landing,float& lift,UInt8** landingBody=nullptr,UInt8* current=nullptr)
	{
		if(landingBody) *landingBody=nullptr;
		float floor;
		if(!ProbeSurface(b,n,source,other,h0,floor)) return false;
		V3 d=desired-other; d.z=0;
		V3 side=Norm(Cross(d,V3{0,0,1}))*0.22f*h0;
		const V3 candidates[4]={desired,other+d*0.70f,other+d*0.75f+side,other+d*0.75f-side};
		for(V3 p:candidates)
		{
			p.z=other.z;
			float z;
			if(Len(p-other)>0.9f*h0||Len(p-other)<0.12f*h0) continue;
			UInt8* candidate=nullptr;
			if(!ProbeSurface(b,n,source,p,h0,z,&candidate)||!LandingHeight(other.z,floor,z,h0,p.z)) continue;
			if(landingBody&&(!candidate||!ContactMotionKnown(candidate))) continue;
			bool mobile=landingBody&&At<UInt8>(candidate,hk::kMotionType)!=hk::kFixed;
			if(mobile&&candidate!=current) continue;
			float extra=fmaxf(0.f,p.z-start.z);
			float clearance=fmaxf(g_cfg.stepLift*h0,0.08f*h0+extra*0.35f);
			float apex=fmaxf(p.z,start.z)+clearance;
			V3 from={start.x,start.y,apex},to={p.x,p.y,apex},hit;
			if(RaycastEnvironmentState(b,n,source,from,to,hit)!=RayState::Clear) continue;
			if(!LandingPatch(b,n,source,p,h0,z,mobile?candidate:nullptr)) continue;
			if(landingBody) *landingBody=candidate;
			landing=p; lift=clearance; return true;
		}
		return false;
	}

	// Repartition de charge entre appuis : geometrie, force disponible, transition continue.
	// Une jambe en l'air n'a jamais de charge, meme pendant le lissage.
	void LoadDistribution(V3 com,const V3* foot,const bool* grounded,const float* capacity,float dt,float t0,float* load)
	{
		float a=grounded[0]?Unit(capacity[0]):0.f,b=grounded[1]?Unit(capacity[1]):0.f;
		if(!(a+b>1e-5f)) {load[0]=load[1]=0.f;return;}
		if(a<=1e-5f) {load[0]=0.f;load[1]=1.f;return;}
		if(b<=1e-5f) {load[0]=1.f;load[1]=0.f;return;}
		V3 axis=foot[1]-foot[0],offset=com-foot[0];axis.z=offset.z=0.f;
		float d2=Dot(axis,axis),u=d2>1e-8f?Unit(Dot(offset,axis)/d2):0.5f;
		float w0=a*(0.2f+0.8f*(1.f-u)),w1=b*(0.2f+0.8f*u);
		float desired=w0/(w0+w1);
		float previous=load[0]+load[1]>0.5f?Unit(load[0]):desired;
		float alpha=1.f-expf(-8.f*fmaxf(0.f,dt)/fmaxf(0.01f,t0));
		load[0]=Unit(previous+(desired-previous)*alpha);load[1]=1.f-load[0];
	}
	float FatigueAvailability(float fatigue) { return 1.f-0.60f*Unit(fatigue); }
	float AccumulateFatigue(float fatigue,float work,float dt,float t0)
	{
		// Petite perte locale irreversiblement pendant cette reaction de mort, bornee.
		return Unit(Unit(fatigue)+Unit(work)*0.32f*fmaxf(0.f,dt)/fmaxf(0.01f,t0));
	}
	float LegCapacity(const MuscleTask& m,int s)
	{ return Unit(m.legPower[s])*FatigueAvailability(m.legFatigue[s]); }
	float ArmCapacity(const MuscleTask& m,int s)
	{ return Unit(m.armPower[s])*FatigueAvailability(m.armFatigue[s]); }

	// Enveloppe continue : pas de changement instantane de pente au debut
	// du relachement ni a la duree limite. Un nouvel impact peut raccourcir
	// cette duree mais ne restaure jamais une vitalite deja perdue.
	float StandVitality(float age,float duration,float hold)
	{
		if(!std::isfinite(age)||!std::isfinite(duration)||!std::isfinite(hold)||age<0.f||duration<=0.f||age>=duration)
			return 0.f;
		float start=duration*Clamp(hold,0.f,0.95f);
		float u=Unit((age-start)/(duration-start));
		return 1.f-u*u*(3.f-2.f*u);
	}
	float KneeYieldDemand(float vital,float capacity,float load,float height,float descent,bool grounded)
	{
		if(!std::isfinite(vital)||!std::isfinite(capacity)||!std::isfinite(load)||
			!std::isfinite(height)||!std::isfinite(descent)) return 0.f;
		float weak=1.f-Unit(vital)*Unit(capacity);
		// Une jambe saine ne flanche pas uniquement parce qu'elle porte la charge.
		// Sous charge, l'affaissement et la vitesse descendante amplifient la faiblesse.
		float stress=grounded?0.35f*Unit(load)+0.20f*Unit((0.95f-height)/0.40f)+0.15f*Unit(descent/0.65f):0.f;
		return Unit(weak*(0.60f+stress));
	}
	float SmoothKneeYield(float previous,float target,float dt,float t0)
	{
		if(!std::isfinite(previous)||!std::isfinite(target)||!std::isfinite(dt)||!std::isfinite(t0)||dt<=0.f||t0<=0.f)
			return Unit(previous);
		float rate=target>previous?8.f:3.f;
		return Unit(previous+(Unit(target)-previous)*(1.f-expf(-rate*dt/fmaxf(0.01f,t0))));
	}
	float StanceHeight(float h,float sag,float vital,const float* load,const float* yield)
	{
		float collapse=Unit(1.f-Unit(vital)+Unit(vital)*Unit(load[0]*yield[0]+load[1]*yield[1]));
		return h*(1.f-Unit(sag)*collapse);
	}
	float StandPoseScale(float vital,float fallPose)
	{
		float base=Unit(fallPose);
		return base+(1.f-base)*Unit(vital);
	}
	// Choix de la jambe de balancement : garder un appui assez fort, decharger
	// la jambe qui part et privilegier un pas lateral non croise.
	int AdaptiveSwingFoot(V3 cp,const V3* foot,const bool* grounded,const float* capacity,const float* load,V3 right,float h)
	{
		if(!(h>0.f)||!Finite(cp)) return -1;
		right.z=0.f;right=Norm(right);
		int best=-1;float bestScore=-1e30f;
		for(int s=0;s<2;++s)
		{
			int other=1-s;
			if(!grounded[other]||capacity[other]<0.16f||capacity[s]<0.12f) continue;
			V3 travel=cp-foot[s],fromSupport=cp-foot[other];travel.z=fromSupport.z=0.f;
			float side=s?1.f:-1.f;
			float cross=fmaxf(0.f,-side*Dot(fromSupport,right)/h);
			float score=0.85f*Unit(capacity[other])+0.35f*Unit(capacity[s])
				+0.30f*(1.f-Unit(load[s]))-0.38f*Len(travel)/h-0.95f*cross;
			if(score>bestScore) {bestScore=score;best=s;}
		}
		return best;
	}
	// Un pas peut franchir legerement l'axe du pied porteur si le point de capture
	// le justifie. Un arc avant/arriere contourne le pied, sans pretendre a un sweep.
	V3 AdaptiveLanding(V3 cp,V3 other,V3 right,V3 err,int s,float h,float width,float zone,V3& arc,bool allowCross=true)
	{
		arc={};
		if(!(h>0.f)) return other;
		right.z=0.f;right=Norm(right);err.z=0.f;
		V3 target=cp+err*(0.5f*zone);target.z=other.z;
		V3 d=target-other;
		if(Len(right)>0.5f)
		{
			float sign=s?1.f:-1.f;
			float lateral=Dot(d,right)*sign;
			float separation=Clamp(width*0.45f,0.06f*h,0.17f*h);
			if(!allowCross||lateral>=-0.20f*h)
			{
				d=d+right*((fmaxf(separation,lateral)-lateral)*sign);
			}
			else
			{
				// Traverser seulement si la cible de recuperation est franchement de l'autre cote.
				float crossed=fmaxf(-0.25f*h,lateral);
				d=d+right*((crossed-lateral)*sign);
				V3 forward=Norm(Cross(V3{0,0,1},right));
				if(Dot(d,forward)<0.f) forward=forward*-1.f;
				arc=forward*(0.14f*h);
			}
		}
		float length=Len(d);
		if(length>0.90f*h) d=d*(0.90f*h/length);
		return other+d;
	}
	// Trajectoire de recuperation : vitesse de la cible nulle aux deux extremites,
	// y compris pour le mouvement vertical et l'arc lateral. Pas de teleportation.
	V3 AdaptiveStepTarget(V3 start,V3 target,V3 arc,float lift,float phase)
	{
		float u=Unit(phase),u2=u*u;
		float ease=u2*u*(10.f+u*(-15.f+6.f*u));
		float bump=16.f*u2*(1.f-u)*(1.f-u);
		V3 goal=start+(target-start)*ease+arc*bump;
		goal.z+=lift*bump;
		return goal;
	}
	float AdaptiveStepElapsed(DWORD start,DWORD now)
	{ return float(now-start)*0.001f; }
	bool StepLandingReady(V3 position,V3 target,V3 relativeVelocity,float h,float t0)
	{
		if(!Finite(position)||!Finite(target)||!Finite(relativeVelocity)||
			!std::isfinite(h)||!std::isfinite(t0)||!(h>0.f&&t0>0.f)) return false;
		return Len(position-target)<=0.12f*h&&Len(relativeVelocity)<=0.40f*h/t0;
	}
	enum class StepState { Continue, Landed, Aborted };
	StepState AdaptiveStepState(float elapsed,float duration,bool supported,bool arrived)
	{
		if(!std::isfinite(elapsed)||!std::isfinite(duration)||elapsed<0.f||!(duration>=0.05f&&duration<=2.f)||!supported)
			return StepState::Aborted;
		if(elapsed<duration) return StepState::Continue;
		if(arrived) return StepState::Landed;
		// Au plus 120 ms pour finir le geste, sans prolonger l'agonie.
		return elapsed<duration+Clamp(0.25f*duration,0.04f,0.12f)?StepState::Continue:StepState::Aborted;
	}
	// Mise a jour une fois par image AVANT les efforts. Les articulations les plus
	// sollicitees perdent de l'autorite plus vite ; ce n'est pas une simulation metabolique.
	void UpdateFatigue(MuscleTask& m,const Body* b,int n,float dt,float t0,UInt32 signature=0)
	{
		if(!signature) signature=BodySignature(b,n);
		if(signature!=m.fatigueSignature)
		{
			memset(m.jointFatigue,0,sizeof(m.jointFatigue));
			m.fatigueSignature=signature;
		}
		float leg[2]={},arm[2]={},trunk=0.f;int nl[2]={},na[2]={},nt=0;
		for(int k=0;k<n;++k)
		{
			int p=b[k].parent;
			if(p<0||p>=n||!Dyn(b,k)||!Dyn(b,p)) continue;
			float speed=Len(Load3(b[k].rb,hk::kAngVelocity)-Load3(b[p].rb,hk::kAngVelocity));
			if(!std::isfinite(speed)) continue;
			float work=Unit(0.18f+0.18f*speed*t0);
			if(m.hasPose&&m.poseCount==n&&m.poseSignature==signature)
			{
				float error=Len(RotVec(Mul(Mul(RotOf(b[p].rb),m.pose[k]),Tr(RotOf(b[k].rb)))));
				if(std::isfinite(error)) work=Unit(work+0.32f*error);
			}
			m.jointFatigue[k]=AccumulateFatigue(m.jointFatigue[k],work,dt,t0);
			const char* name=b[k].name?b[k].name:"";int s=SideOf(name);
			if(s>=0&&IsLegBone(name)) {leg[s]+=m.jointFatigue[k];++nl[s];}
			else if(s>=0&&IsArmBone(name)) {arm[s]+=m.jointFatigue[k];++na[s];}
			else if(strstr(name,"Spine")) {trunk+=m.jointFatigue[k];++nt;}
		}
		for(int s=0;s<2;++s) {m.legFatigue[s]=nl[s]?leg[s]/nl[s]:0.f;m.armFatigue[s]=na[s]?arm[s]/na[s]:0.f;}
		m.trunkFatigue=nt?trunk/nt:0.f;
	}

	// Equilibre d'un humain mourant, facon Euphoria. Renvoie false quand il a perdu l'equilibre (`why` dit pourquoi).
	//
	// Unites : longueurs en h0 (hauteur du bassin debout), temps en T0 = racine(h0 / g), le temps de chute naturel du
	// corps ; les reglages sont donc sans unite et valent quelle que soit l'echelle du moteur physique.
	//
	// 1. Ses jambes le portent : un ressort entre ses pieds d'appui et son bassin pousse le haut du corps vers le haut
	//    et, avec la meme force, ses jambes d'appui contre le sol (action = reaction). Sans pied pose, rien ne le
	//    porte ; une jambe touchee porte peu ; quand ses forces s'en vont le ressort faiblit et vise plus bas : ses
	//    genoux plient, puis il ne tient plus.
	// 2. Il se retient : le haut du corps est rappele au-dessus de ses appuis, en poussant ses pieds dans l'autre sens,
	//    mais pas plus fort que ses pieds n'accrochent (fGrip). Une balle plus forte que ca le fait partir.
	// 3. Il fait des pas : le point de capture (centre de masse + vitesse x T0 : la ou il doit poser le pied pour
	//    s'arreter, formule du pendule inverse) sort de la zone de ses appuis -> le pied le plus loin se leve et va
	//    s'y poser.
	// 4. Son tronc est ramene vers la verticale, penche vers ou il part, tant que ses jambes le portent.
	// 5. Il a perdu quand il penche trop, que ses jambes ont plie, qu'il n'a plus d'appui ou qu'il part trop vite.
	bool BalanceHumanoid(MuscleTask& m, const Body* b, int n, int chest, int pelvis, float age, float dt, float vital,
		DWORD now, bool* touched, const char*& why)
	{
		m.balanceGrounded[0]=m.balanceGrounded[1]=false;
		m.balanceArmSample={};
		static const char* kFoot[2] = {"Bip01 L Foot", "Bip01 R Foot"};
		static const char* kCalf[2] = {"Bip01 L Calf", "Bip01 R Calf"};
		int foot[2], calf[2];
		bool lower[kMaxBodies] = {};
		for (int s = 0; s < 2; ++s)
		{
			foot[s] = FindBody(b, n, kFoot[s]);
			calf[s] = FindBody(b, n, kCalf[s]);
			if (!Dyn(b, foot[s]) || !Dyn(b, calf[s])) { why = "jambe sans physique"; return false; }
			lower[foot[s]] = lower[calf[s]] = true;
		}
		if (!Dyn(b, pelvis) || pelvis == chest) { why = "bassin sans physique"; return false; }

		const float g = Len(GravityOf(b[chest].rb));
		const float h0 = m.h0;
		if (!std::isfinite(g) || !std::isfinite(h0) || !std::isfinite(dt) || g <= 0.f || h0 <= 0.f || dt <= 0.f)
		{ why = "parametres physiques invalides"; return false; }
		const float T0 = sqrtf(h0 / g);
		const V3 up = {0.f, 0.f, 1.f};

		// centre de masse et vitesse du corps entier ; masse du haut du corps (tout sauf mollets et pieds)
		float M = 0.f, Mup = 0.f;
		V3 com = {0, 0, 0}, comV = {0, 0, 0};
		for (int k = 0; k < n; ++k)
		{
			if (!Dyn(b, k)) continue;
			float mk = MassOf(b[k].rb);
			com = com + BodyCenter(b[k].rb) * mk;
			comV = comV + Load3(b[k].rb, hk::kLinVelocity) * mk;
			M += mk;
			if (!lower[k]) Mup += mk;
		}
		if (!(M>0.f&&Mup>0.f) || !std::isfinite(M)||!std::isfinite(Mup)||!Finite(com)||!Finite(comV)) { why="masse ou vitesse invalide"; return false; }
		com = com * (1.f / M);
		comV = comV * (1.f / M);

		// pieds d'appui : ceux qui ne font pas de pas et sont poses (sous le bassin, sans vitesse verticale)
		V3 fp[2] = {BodyCenter(b[foot[0]].rb), BodyCenter(b[foot[1]].rb)};
		V3 pel = BodyCenter(b[pelvis].rb);
		bool adaptive=m.dying&&g_cfg.adaptiveDeaths;
		if(adaptive&&m.stanceObserved) vital=fminf(Unit(vital),m.stanceVital);
		if(!adaptive&&m.stepFoot>=0&&now>=m.stepEnd) {m.stepFoot=-1;m.lastStepEnd=now;m.stepAnchor={};}
		float stepElapsed=adaptive&&m.stepFoot>=0?AdaptiveStepElapsed(m.stepStarted,now):0.f;
		bool checkLanding=adaptive&&m.stepFoot>=0&&stepElapsed>=m.stepDur;
		FloorSample floors[2]={};
		bool grounded[2];
		int ng = 0;
		float base = 0.f, powerSum = 0.f;
		float capacity[2]={adaptive?LegCapacity(m,0):m.legPower[0],adaptive?LegCapacity(m,1):m.legPower[1]};
		V3 mid = {0, 0, 0};
		for (int s = 0; s < 2; ++s)
		{
			float vz=Load3(b[foot[s]].rb,hk::kLinVelocity).z;
			grounded[s]=(s!=m.stepFoot||checkLanding)&&pel.z-fp[s].z>0.3f*h0;
			if(grounded[s]&&g_cfg.terrainAware)
				grounded[s]=ReadFloorSupport(b,n,b[foot[s]].rb,h0,floors[s]);
			grounded[s]=grounded[s]&&fabsf(vz-floors[s].velocity.z)<0.8f*h0/T0;
		}
		if(adaptive&&m.stepFoot>=0)
		{
			int f=m.stepFoot,other=1-f;
			bool supported=grounded[other]&&capacity[other]>=0.16f&&capacity[f]>=0.12f&&vital>0.15f
				&&ResolveStepAnchor(m.stepAnchor,floors[other].surface,h0,m.stepStart,m.stepTarget);
			bool arrived=checkLanding&&grounded[f]&&StepLandingReady(fp[f],m.stepTarget,
				Load3(b[foot[f]].rb,hk::kLinVelocity)-floors[f].velocity,h0,T0);
			StepState state=AdaptiveStepState(stepElapsed,m.stepDur,supported,arrived);
			// Ne compter le pied mobile comme appui que si le geste se termine avec succes.
			// En cas d'abandon, le prochain echantillon reevaluera sa situation.
			grounded[f]=state==StepState::Landed;
			if(state!=StepState::Continue)
			{m.stepFoot=-1;m.stepAnchor={};m.lastStepEnd=now;}
		}
		for (int s = 0; s < 2; ++s)
		{
			m.balanceGrounded[s]=grounded[s];
			if (!grounded[s]) continue;
			++ng;
			base += fp[s].z;
			mid = mid + fp[s];
			powerSum += capacity[s];
		}
		if(adaptive) LoadDistribution(com,fp,grounded,capacity,dt,T0,m.loadShare);
		V3 surfaceV=SupportVelocity(floors,grounded,adaptive&&m.loadShare[0]+m.loadShare[1]>0.5f?m.loadShare:nullptr);
		V3 relativeCOM=comV-surfaceV;
		if(!adaptive&&m.stepFoot>=0&&m.stepAnchor.surface)
		{
			int s=1-m.stepFoot;
			if(!grounded[s]||!ResolveStepAnchor(m.stepAnchor,floors[s].surface,h0,m.stepStart,m.stepTarget))
			{m.stepFoot=-1;m.stepAnchor={};m.lastStepEnd=now;}
		}
		float power = 0.f, h = h0;
		if (ng)
		{
			base /= ng;
			mid = mid * (1.f / ng);
			power = powerSum / ng * vital;
			if(adaptive)
			{
				V3 weighted=fp[0]*m.loadShare[0]+fp[1]*m.loadShare[1];
				if(m.loadShare[0]+m.loadShare[1]>0.5f)
				{
					mid=mid*0.65f+weighted*0.35f;
					power=(0.70f*powerSum/ng+0.30f*(capacity[0]*m.loadShare[0]+capacity[1]*m.loadShare[1]))*vital;
				}
			}
			h = pel.z - base;
			m.groundZ += (base - m.groundZ) * Clamp(dt * 5.f, 0.f, 1.f);
			m.airTime = 0.f;
		}
		else m.airTime += dt;

		// force (acceleration a, monde) sur tout le haut du corps, et la meme force en sens inverse sur les jambes d'appui
		auto pushOffLegs = [&](V3 a)
		{
			V3 dv = a * dt;
			const float cap = 10.f * g * dt;
			float factor[2] = {}, scale = 1.f;
			// Le plafond doit reduire TOUTE l'impulsion, pas seulement la reaction des jambes.
			// Sinon le controleur injecte de la quantite de mouvement dans le corps.
			for (int s = 0; s < 2; ++s)
			{
				if (!grounded[s]) continue;
				float share=adaptive?m.loadShare[s]:powerSum>0.f?capacity[s]/powerSum:1.f/ng;
				float ml = MassOf(b[calf[s]].rb) + MassOf(b[foot[s]].rb);
				if (!(ml > 0.f)) return;
				factor[s] = -Mup * share / ml;
				float l = Len(dv * factor[s]);
				if (l > cap && l > 0.f)
				{
					float smax = cap / l;
					if (smax < scale) scale = smax;
				}
			}
			dv = dv * scale;
			for (int k = 0; k < n; ++k)
			{
				if (lower[k] || !Dyn(b, k)) continue;
				AddLinVel(b[k].rb, dv);
				touched[k] = true;
			}
			for (int s = 0; s < 2; ++s)
			{
				if (!grounded[s]) continue;
				V3 r = dv * factor[s];
				AddLinVel(b[calf[s]].rb, r);
				AddLinVel(b[foot[s]].rb, r);
				touched[calf[s]] = touched[foot[s]] = true;
			}
		};

		float vz=Load3(b[pelvis].rb,hk::kLinVelocity).z-surfaceV.z;
		if(adaptive)
		{
			m.stanceVital=m.stanceObserved?fminf(m.stanceVital,Unit(vital)):Unit(vital);
			m.stanceObserved=true;
			vital=m.stanceVital;
			for(int s=0;s<2;++s)
			{
				float height=(pel.z-fp[s].z)/h0;
				float desired=KneeYieldDemand(vital,capacity[s],m.loadShare[s],height,-vz*T0/h0,grounded[s]);
				m.kneeYield[s]=SmoothKneeYield(m.kneeYield[s],desired,dt,T0);
			}
		}
		if (ng)
		{
			// 1. les jambes portent : poids + ressort vers la hauteur voulue (plus basse quand ses forces s'en vont)
			float hd=adaptive?StanceHeight(h0,g_cfg.sag,vital,m.loadShare,m.kneeYield):
				h0*(1.f-g_cfg.sag*(1.f-vital));
			float kp = Clamp(g_cfg.legStiffness / (T0 * T0), 0.f, 0.5f / (dt * dt));
			float kd = Clamp(g_cfg.legDamping / T0, 0.f, 0.8f / dt);
			float az = Clamp(g + kp * (hd - h) - kd * vz, 0.f, g_cfg.legMaxForce * g) * power;

			// 2. il se retient au-dessus de ses appuis, dans la limite de l'adherence de ses pieds
			V3 e = {mid.x - com.x, mid.y - com.y, 0.f};
			V3 ah = e * Clamp(g_cfg.holdGain / (T0 * T0), 0.f, 0.5f / (dt * dt))
				- V3{relativeCOM.x,relativeCOM.y,0.f}*Clamp(g_cfg.holdDamping/T0,0.f,0.8f/dt);
			float lim = g_cfg.friction * g * power, la = Len(ah);
			if (la > lim) ah = ah * (lim / la);
			pushOffLegs(V3{ah.x, ah.y, az});
		}

		// 3. point de capture et pas
		float lead = g_cfg.stepLead * T0;
		V3 cp={com.x+relativeCOM.x*lead,com.y+relativeCOM.y*lead,0.f};
		float zone = g_cfg.stepZone * h0;
		V3 closest;
		float d = SupportDistance(cp,fp,grounded,closest);
		V3 ed = {cp.x - closest.x, cp.y - closest.y, 0.f};
		if (Len(ed) > 1e-4f) m.errDir = Norm(ed);
		m.imbalance = Clamp((d - zone) / (0.5f * h0), 0.f, 1.f);
		if(adaptive)
		{
			V3 spine=Norm(BodyCenter(b[chest].rb)-pel);
			V3 angular=(Load3(b[chest].rb,hk::kAngVelocity)+Load3(b[pelvis].rb,hk::kAngVelocity))*0.5f;
			m.balanceArmSample={spine,angular,relativeCOM,ed,h0,T0,m.imbalance,
				Len(spine)>0.5f&&Finite(angular)&&Finite(relativeCOM)&&Finite(ed)};
		}

		if (m.stepFoot < 0 && d > zone && vital > 0.15f && now - m.lastStepEnd > 60 && now>=m.nextStepProbe)
		{
			V3 right=fp[1]-fp[0];right.z=0.f;right=Norm(right);
			V3 facing=ToWorld(b[chest].rb,m.chestForwardLocal);facing.z=0.f;
			if(Len(facing)>0.5f) right=Norm(Cross(facing,up)); // orientation anatomique, meme apres un pas croise
			int f=adaptive?AdaptiveSwingFoot(cp,fp,grounded,capacity,m.loadShare,right,h0):SwingFoot(cp,fp,grounded);
			if (f >= 0 && grounded[1 - f])
			{
				V3 other = fp[1 - f];
				// cible : le point de capture, un peu au-dela, en gardant ce pied de son cote
				V3 lat = fp[f] - other;
				lat.z = 0.f;
				lat = lat - m.errDir * Dot(lat, m.errDir);
				float half = m.stanceWidth * 0.5f;
				lat = Len(lat) > 1e-3f ? Norm(lat) * half : Cross(m.errDir, up) * (f ? -half : half);
				V3 t = cp + m.errDir * (zone * 0.5f) + lat;
				V3 reach = {t.x - other.x, t.y - other.y, 0.f};
				float maxStep = 0.9f * h0; // pas plus long que la jambe
				if (Len(reach) > maxStep) reach = Norm(reach) * maxStep;
				V3 landing = {other.x + reach.x, other.y + reach.y, other.z};
				m.stepArc={};m.stepAnchor={};
				if(adaptive) landing=AdaptiveLanding(cp,other,right,m.errDir,f,h0,m.stanceWidth,zone,m.stepArc,!g_cfg.terrainAware);
				bool validLanding = true;
				m.adaptiveLift=g_cfg.stepLift*h0;
				if(g_cfg.terrainAware)
				{
					V3 desired=landing;
					UInt8* destination=nullptr;
					validLanding=PlanLanding(b,n,b[foot[1-f]].rb,other,fp[f],desired,h0,landing,m.adaptiveLift,&destination,floors[1-f].surface);
					if(validLanding) validLanding=CaptureStepAnchor(m.stepAnchor,floors[1-f].surface,destination,fp[f],landing);
					m.stepArc={}; // pas de trajectoire croisee en mode terrain
					if(adaptive&&Len(right)>0.5f&&Dot(landing-other,right)*(f?1.f:-1.f)<0.02f*h0) validLanding=false;
					if(!validLanding) m.nextStepProbe=now+120;
				}
				if (validLanding)
				{
					m.stepTarget = landing;
					m.stepStart = fp[f];
					m.stepFoot = f;
					float tempo=adaptive?m.death.motion.tempo:1.f;
					if(adaptive) tempo*=Clamp(0.78f+0.35f*(1.f-capacity[f])+0.15f*(1.f-m.imbalance),0.7f,1.3f);
					m.stepDur=Clamp(g_cfg.stepTime*T0*tempo,0.05f,2.f);
					m.stepStarted=now;
					m.stepEnd = now + (DWORD)(m.stepDur * 1000.f);
					++m.steps;
				}
			}
		}
		if (m.stepFoot >= 0)
		{
			int f = m.stepFoot;
			float phase=adaptive?Unit(AdaptiveStepElapsed(m.stepStarted,now)/m.stepDur):
				Clamp(1.f - (float)(m.stepEnd - now) / (m.stepDur * 1000.f), 0.f, 1.f);
			V3 want;
			if(adaptive) want=AdaptiveStepTarget(m.stepStart,m.stepTarget,m.stepArc,m.adaptiveLift,phase);
			else
			{
				float ease = phase * phase * (3.f - 2.f * phase);
				float arc=sinf(3.14159f*phase);
				want=m.stepStart+(m.stepTarget-m.stepStart)*ease+m.stepArc*arc;
				want.z+=m.adaptiveLift*arc;
			}
			float w = 6.f / m.stepDur;                              // le pied suit sa trajectoire en une fraction du pas
			PullBody(b,foot[f],pelvis,want,w*w,2.f*w,2.f*h0/m.stepDur,Clamp(capacity[f]*vital,0.f,1.f),dt);
			touched[foot[f]] = touched[pelvis] = true;
		}

		// 4. tronc ramene vers la verticale, penche vers ou il part, avec un leger balancement
		V3 spine = Norm(BodyCenter(b[chest].rb) - pel);
		if (power > 0.f)
		{
			V3 hv={relativeCOM.x,relativeCOM.y,0.f};
			float speed = Len(hv), vref = h0 / T0;
			V3 leanDir = speed > 0.02f * vref ? hv * (1.f / speed) : m.fallDir;
			float lean = Clamp(0.5f * speed / vref, 0.f, 0.5f);
			V3 side = Norm(Cross(leanDir, up));
			float phase=m.dying&&g_cfg.adaptiveDeaths?m.death.motion.phase:0.f;
			V3 want=Norm(up+leanDir*lean+side*(g_cfg.sway*sinf(age*4.8f+phase))
				+m.fallDir*(g_cfg.sway*0.5f*sinf(age*3.1f+phase)));
			if(adaptive)
			{
				V3 lateral=fp[1]-fp[0];lateral.z=0.f;lateral=Norm(lateral);
				float asymmetry=capacity[0]-capacity[1];
				want=Norm(want+lateral*(0.18f*asymmetry*(1.f-vital))+leanDir*(0.22f*m.trunkFatigue));
			}
			V3 turn = TurnTo(spine, want, 3.14159f);
			V3 wWant = turn * (g_cfg.uprightGain / T0)*(adaptive?FatigueAvailability(m.trunkFatigue):1.f);
			V3 wNow = (Load3(b[chest].rb, hk::kAngVelocity) + Load3(b[pelvis].rb, hk::kAngVelocity)) * 0.5f;
			V3 dw = (wWant - wNow) * (Clamp(dt * 3.f / T0, 0.f, 1.f) * Clamp(power, 0.f, 1.f));
			AddAngVel(b[chest].rb, dw);
			AddAngVel(b[pelvis].rb, dw);
			touched[chest] = touched[pelvis] = true;
		}

		// 5. a-t-il perdu l'equilibre ? (pas pendant les premiers instants : le ragdoll se pose)
		if (age > 0.15f)
		{
			if (spine.z < cosf(g_cfg.maxTilt * 3.14159f / 180.f)) { why = "il penche trop"; return false; }
			if (ng && h < g_cfg.minHeight * h0) { why = "ses jambes ont plie"; return false; }
			if (m.airTime > 1.2f * T0) { why = "plus d'appui"; return false; }
			if (d > 1.6f * h0) { why = "il part trop vite"; return false; }
		}
		return true;
	}

	// Preparation du relever : ramener pieds et mains au sol, puis aider le bassin a monter
	// uniquement si un membre porte. Aucun changement de knockedState, le jeu decide de se relever.
	enum class RecoveryStage { Wait, Tuck, Brace, Raise, Handoff };
	RecoveryStage ChooseRecovery(float height,float tilt,float speed,float h0,float t0,bool supported,bool faceUp)
	{
		if (!(h0>0.f && t0>0.f) || !std::isfinite(height) || !std::isfinite(tilt) || !std::isfinite(speed))
			return RecoveryStage::Wait;
		if(speed>0.65f*h0/t0) return RecoveryStage::Wait;
		if(height>0.72f*h0&&tilt>0.65f) return supported?RecoveryStage::Handoff:RecoveryStage::Wait;
		if (faceUp && height<0.45f*h0) return RecoveryStage::Tuck;
		return supported ? RecoveryStage::Raise : RecoveryStage::Brace;
	}
	// Attendre une courte periode d'appui stable avant de charger le membre.
	RecoveryStage GateRecovery(RecoveryStage desired,bool supported,float dt,float& stable)
	{
		if(!supported||desired==RecoveryStage::Wait||!std::isfinite(dt)||dt<=0.f||dt>0.05f)
		{stable=0.f;return desired==RecoveryStage::Raise||desired==RecoveryStage::Handoff?RecoveryStage::Wait:desired;}
		stable=fminf(0.20f,stable+dt);
		if(stable<0.10f&&(desired==RecoveryStage::Raise||desired==RecoveryStage::Handoff)) return RecoveryStage::Wait;
		return desired;
	}
	V3 RecoveryGoal(V3 current,V3 support,float ground,float h,float heightFraction)
	{
		V3 d=support-current; d.z=0;
		float len=Len(d),maxMove=0.18f*h;
		if(len>maxMove&&len>0.f) d=d*(maxMove/len);
		V3 goal=current+d; goal.z=ground+heightFraction*h;
		return goal;
	}
	bool RecoverHumanoid(MuscleTask& m,const Body* b,int n,int chest,int pelvis,float dt,DWORD now,bool* touched)
	{
		if (!Dyn(b,chest) || !Dyn(b,pelvis) || m.h0<=0.f) return false;
		float g=Len(GravityOf(b[chest].rb)),h=m.h0,t0=sqrtf(h/g);
		V3 p=BodyCenter(b[pelvis].rb),c=BodyCenter(b[chest].rb);
		if(!Finite(p)||!Finite(c)||!std::isfinite(t0)||!(t0>0.f)) {m.recoveryStable=0.f;return false;}
		float ground=0.f;V3 supportV={};int contacts=0;
		const char* feet[2]={"Bip01 L Foot","Bip01 R Foot"};
		const char* hands[2]={"Bip01 L Hand","Bip01 R Hand"};
		const char* shoulders[2]={"Bip01 L UpperArm","Bip01 R UpperArm"};
		int fs[2],hs[2],sh[2],support=-1,handSupport=-1;
		bool footOn[2]={},handOn[2]={};
		for(int s=0;s<2;++s)
		{
			fs[s]=FindBody(b,n,feet[s]); hs[s]=FindBody(b,n,hands[s]); sh[s]=FindBody(b,n,shoulders[s]);
			FloorSample footFloor={},handFloor={};
			footOn[s]=Dyn(b,fs[s])&&ReadFloorSupport(b,n,b[fs[s]].rb,h,footFloor);
			handOn[s]=Dyn(b,hs[s])&&ReadFloorSupport(b,n,b[hs[s]].rb,h,handFloor);
			if(footOn[s]&&m.legPower[s]>0.20f)
			{
				if(support<0||m.legPower[s]>m.legPower[1-s]) support=fs[s];
				ground+=footFloor.point.z;supportV=supportV+footFloor.velocity;++contacts;
			}
			if(handOn[s]&&m.armPower[s]>0.20f)
			{
				if(handSupport<0||m.armPower[s]>m.armPower[1-s]) handSupport=hs[s];
				ground+=handFloor.point.z;supportV=supportV+handFloor.velocity;++contacts;
			}
		}
		if(contacts) {ground/=contacts;supportV=supportV*(1.f/contacts);}
		else if(!ProbeSurface(b,n,b[pelvis].rb,p,h,ground)) {m.recoveryStable=0.f;return false;}
		V3 spine=Norm(c-p),forward=Norm(ToWorld(b[chest].rb,m.chestForwardLocal));
		RecoveryStage desired=ChooseRecovery(p.z-ground,spine.z,Len(Load3(b[chest].rb,hk::kLinVelocity)-supportV),h,t0,contacts>0,forward.z>0.45f);
		RecoveryStage stage=GateRecovery(desired,contacts>0,dt,m.recoveryStable);
		if(stage==RecoveryStage::Handoff) {m.duration=0.f;return false;}
		if(stage==RecoveryStage::Wait) return false;
		if(m.recoveryStage!=int(stage))
		{
			m.recoveryStage=int(stage);
			if(g_cfg.verbose) Log("Relever %08X : phase %d, appui pied %d, main %d",m.refID,int(stage),support>=0,handSupport>=0);
		}
		if (!m.recoveryStart) { m.recoveryStart=now; if(g_cfg.verbose) Log("Relever %08X : preparation physique",m.refID); }
		if (now-m.recoveryStart>1100) { m.duration=0.f; return false; }
		V3 horizontal=spine; horizontal.z=0;
		if (Len(horizontal)<0.1f) { horizontal=m.fallDir; horizontal.z=0; }
		if (Len(horizontal)<0.1f) horizontal={0,1,0};
		horizontal=Norm(horizontal);
		V3 side=Cross(horizontal,V3{0,0,1});
		float fade=(1.f-Clamp(float(now-m.recoveryStart)/1100.f,0.f,1.f))*LivingEnvelope((now-m.start)/1000.f,m.duration);
		for(int s=0;s<2;++s)
		{
			float sign=s?1.f:-1.f;
			if (Dyn(b,fs[s]) && !footOn[s])
			{
				V3 goal=p-horizontal*((stage==RecoveryStage::Tuck?0.12f:0.30f)*h)+side*(sign*0.15f*h); float z;
				if(ProbeSurface(b,n,b[fs[s]].rb,goal,h,z))
				{
					goal.z=z+0.07f*h;
					if(m.legRest[s]<=0.f||Len(goal-p)<=0.97f*m.legRest[s])
					{
						PullBody(b,fs[s],pelvis,goal,35.f,10.f,0.8f*h/t0,fade*0.6f*m.legPower[s],dt);
						touched[fs[s]]=touched[pelvis]=true;
					}
				}
			}
			if (Dyn(b,hs[s]) && sh[s]>=0 && !handOn[s])
			{
				V3 shoulder=BodyCenter(b[sh[s]].rb),goal=shoulder+side*(sign*0.13f*h);
				// Sur le dos, rapprocher une main du cote oppose pour amorcer le roulis.
				if(stage==RecoveryStage::Tuck && s==1) goal=shoulder-side*(0.25f*h);
				float z;
				if(ProbeSurface(b,n,b[hs[s]].rb,goal,h,z))
				{
					goal.z=z+0.06f*h;
					if(Len(goal-shoulder)<(m.armReach[s]>0.f?0.95f*m.armReach[s]:0.72f*h))
					{
						PullBody(b,hs[s],chest,goal,40.f,10.f,h/t0,fade*0.6f*m.armPower[s],dt);
						touched[hs[s]]=touched[chest]=true;
					}
				}
			}
		}
		if(stage==RecoveryStage::Raise)
		{
			if(support>=0)
			{
				V3 goal=RecoveryGoal(p,BodyCenter(b[support].rb),ground,h,0.68f);
				PullBody(b,pelvis,support,goal,22.f,9.f,0.5f*h/t0,fade*0.5f,dt);
				touched[pelvis]=touched[support]=true;
			}
			if(handSupport>=0)
			{
				// Le bras porte une partie du tronc pendant que les jambes se replient.
				V3 goal=RecoveryGoal(c,BodyCenter(b[handSupport].rb),ground,h,0.75f);
				PullBody(b,chest,handSupport,goal,18.f,8.f,0.4f*h/t0,fade*0.35f,dt);
				touched[chest]=touched[handSupport]=true;
			}
		}
		return true;
	}

	// Le modele des creatures utilise les extremites réellement en contact. Impulsions internes opposees,
	// sans annulation de la gravite dans le vide. Cas inconnus : abandon de l'appui, pas de flottement.
	// Distance au polygone convexe d'appui (XY). Avec 1/2 contacts : point/segment.
	float CrossXY(V3 a,V3 b,V3 c) { return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x); }
	float FootprintDistance(V3 p,const V3* points,int count,V3& nearest)
	{
		p.z=0.f;
		if(count<=0||count>16) { nearest=p; return 0.f; }
		V3 s[16],hull[32];
		for(int i=0;i<count;++i)
		{
			s[i]=points[i]; s[i].z=0.f;
			for(int j=i;j>0&&(s[j].x<s[j-1].x||(s[j].x==s[j-1].x&&s[j].y<s[j-1].y));--j)
			{ V3 tmp=s[j];s[j]=s[j-1];s[j-1]=tmp; }
		}
		int unique=0;
		for(int i=0;i<count;++i) if(!unique||Len(s[i]-s[unique-1])>=1e-5f) s[unique++]=s[i];
		if(unique==1) return DistToSegmentXY(p,s[0],s[0],nearest);
		int u=0;
		for(int i=0;i<unique;++i)
		{
			while(u>=2&&CrossXY(hull[u-2],hull[u-1],s[i])<=0.f) --u;
			hull[u++]=s[i];
		}
		int lower=u+1;
		for(int i=unique-2;i>=0;--i)
		{
			while(u>=lower&&CrossXY(hull[u-2],hull[u-1],s[i])<=0.f) --u;
			hull[u++]=s[i];
		}
		--u;
		bool inside=u>=3;
		float best=1e30f;
		for(int i=0;i<u;++i)
		{
			V3 q; V3 a=hull[i],b=hull[(i+1)%u];
			if(CrossXY(a,b,p)<-1e-5f) inside=false;
			float d=DistToSegmentXY(p,a,b,q);
			if(d<best) { best=d; nearest=q; }
		}
		if(inside) { nearest=p; return 0.f; }
		return best;
	}
	bool CreatureContactSupport(MuscleTask& m,const Body* b,int n,int chest,float vital,float dt,bool* touched,bool requireNative=true,bool* selected=nullptr,UInt32 signature=0,float observationDt=0.f)
	{
		if(!(observationDt>0.f)) observationDt=dt;
		if(!signature) signature=BodySignature(b,n);
		if(m.creatureFeetCount<2||m.creatureHeight<=0.f||!m.hasPose||m.poseCount!=n||m.poseSignature!=signature) return false;
		if(m.creatureFeetCount>16||!Dyn(b,chest)||!(dt>0.f)) return false;
		bool supports[kMaxBodies]={};
		float lowerMass=0.f,upperMass=0.f,total=0.f; V3 com={},vel={},points[16],supportV={};
		int count=0; float base=0.f,h=m.creatureHeight;
		V3 c=BodyCenter(b[chest].rb);
		float g=Len(GravityOf(b[chest].rb)),t0=sqrtf(h/g);
		if(!Finite(c)||!std::isfinite(h)||!std::isfinite(t0)||!(t0>0.f)) return false;
		float low=1e30f;
		for(int j=0;j<m.creatureFeetCount;++j)
		{
			int k=m.creatureFeet[j];
			if(k>=0&&k<n&&Dyn(b,k))
			{
				float z=BodyCenter(b[k].rb).z;
				if(std::isfinite(z)) low=fminf(low,z);
			}
		}
		if(!requireNative) m.creatureProbeTime+=observationDt;
		for(int j=0;j<m.creatureFeetCount;++j)
		{
			int k=m.creatureFeet[j];
			if(k<0||k>=n||!Dyn(b,k)||supports[k]) continue;
			V3 p=BodyCenter(b[k].rb);
			if(!Finite(p)) continue;
			FloorSample floor={};
			bool grounded=requireNative?(c.z-p.z>=0.20f*h&&ReadFloorSupport(b,n,b[k].rb,h,floor)):
				m.creatureObservation[j].Observe(Load3(b[k].rb,hk::kLinVelocity).z,p.z-low,c.z-p.z,h,g,observationDt);
			if(!grounded) continue;
			float mass=MassOf(b[k].rb);
			if(!(mass>0.f)||!Finite(p)) continue;
			supports[k]=true; lowerMass+=mass;
			points[count++]=p;base+=p.z;supportV=supportV+(requireNative?floor.velocity:Load3(b[k].rb,hk::kLinVelocity));
		}
		int minContacts=m.creatureFeetCount>=5?3:m.creatureFeetCount>=3?2:1;
		if(count<minContacts||!(lowerMass>0.f))
			return !requireNative&&m.creatureProbeTime<0.12f; // observer sans pousser pendant la courte fenetre initiale
		for(int k=0;k<n;++k) if(Dyn(b,k))
		{
			float mass=MassOf(b[k].rb); total+=mass;
			com=com+BodyCenter(b[k].rb)*mass; vel=vel+Load3(b[k].rb,hk::kLinVelocity)*mass;
			if(!supports[k]) upperMass+=mass;
		}
		if(!(upperMass>0.f&&total>0.f)||!Finite(com)||!Finite(vel)||!Finite(supportV)) return false;
		com=com*(1.f/total); vel=vel*(1.f/total); supportV=supportV*(1.f/count); base/=count;
		V3 cp=com+(vel-supportV)*t0; cp.z=0.f;
		V3 closest; float d=FootprintDistance(cp,points,count,closest);
		if(d>1.1f*h || c.z-base<0.35f*h) return false;
		float morph=m.creatureFeetCount>=5?1.f:m.creatureFeetCount>=3?0.80f:0.60f;
		float power=Clamp(vital,0.f,1.f)*morph;
		V3 err=closest-com; err.z=0;
		V3 rel=vel-supportV; rel.z=0;
		V3 ah=(err*(1.6f*g/h)-rel*(1.3f/t0))*power;
		float capH=g*fmaxf(0.f,g_cfg.friction)*power,l=Len(ah);
		if(l>capH&&l>0.f) ah=ah*(capH/l);
		float az=Clamp(g+(h-(c.z-base))*4.f*g/h-(vel.z-supportV.z)*3.f/t0,0.f,2.f*g)
			*Clamp(g_cfg.balanceSupport*power,0.f,1.f);
		V3 dv={ah.x*dt,ah.y*dt,az*dt};
		float ratio=upperMass/lowerMass,cap=10.f*g*dt;
		if(!Finite(dv)||!std::isfinite(ratio)) return false;
		if(Len(dv)*ratio>cap) dv=dv*(cap/(Len(dv)*ratio));
		for(int k=0;k<n;++k) if(Dyn(b,k))
		{
			AddLinVel(b[k].rb,supports[k]?dv*-ratio:dv); touched[k]=true;
			if(selected) selected[k]=supports[k];
		}
		return true;
	}

	// Echantillonner apres les muscles et la projection, avant le prochain pas Havok.
	void RememberCreatureVelocities(MuscleTask& m,const Body* b,int n)
	{
		for(int j=0;j<m.creatureFeetCount&&j<16;++j)
		{
			int k=m.creatureFeet[j];
			if(k<0||k>=n||!Dyn(b,k)) {m.creatureObservation[j]=FootObservation{};continue;}
			float vz=Load3(b[k].rb,hk::kLinVelocity).z;
			if(std::isfinite(vz)&&m.creatureObservation[j].sampled) m.creatureObservation[j].previousVz=vz;
		}
	}

	// Feedback partiel : le moteur garde la main sur les parents animes. Ne jamais leur ecrire.
	// Les os dynamiques suivent la pose locale capturee, avec une limite de couple modeste.
	int UpdatePartialFeedback(MuscleTask& m,const Body* b,int n,float dt,float authority=1.f)
	{
		if(!std::isfinite(authority)||authority<=0.f) return 0;
		authority=Unit(authority);
		if(!m.hasPose || m.poseCount!=n || m.poseSignature!=BodySignature(b,n)) return 0;
		int done=0;
		for(int k=0;k<n;++k)
		{
			int p=b[k].parent;
			if(p<0||p>=n||!Dyn(b,k)||!b[p].rb) continue;
			UInt8* child=b[k].rb,*parent=b[p].rb;
			float gain=0.3f*g_cfg.poseStrength*authority;
			if(Dyn(b,p))
				JointMuscle(child,parent,m.pose[k],{0,0,0},gain,g_cfg.poseDamping*authority,2.f*authority,dt);
			else if(At<UInt8>(parent,hk::kMotionType)==hk::kKeyframed)
			{
				V3 e=RotVec(Mul(Mul(RotOf(parent),m.pose[k]),Tr(RotOf(child))));
				V3 rel=Load3(child,hk::kAngVelocity)-Load3(parent,hk::kAngVelocity);
				float damping=g_cfg.poseDamping*authority;
				V3 dw=g_cfg.adaptiveDeaths?ImplicitPD(e,rel,gain,damping,1.f,dt):(e*gain-rel*damping)*dt;
				float mag=Len(dw),cap=2.f*dt*60.f*authority;
				if(!std::isfinite(mag)) continue;
				if(mag>cap) dw=dw*(cap/mag);
				AddAngVel(child,dw); // reaction absorbee par l'autorite de l'animation
			}
			else continue;
			Wake(child); if(Dyn(b,p)) Wake(parent);
			++done;
		}
		return done;
	}

	// Renvoie false quand la tache est finie
	// Reflexe de chute guide par la vitesse et l'inclinaison, pas une pose de bras fixe.
	V3 ProtectiveTarget(V3 shoulder,V3 chest,V3 fall,V3 velocity,float reach)
	{
		V3 horizontal=velocity; horizontal.z=0;
		V3 direction=Norm(horizontal);
		if(Len(direction)<0.1f) { fall.z=0; direction=Norm(fall); }
		V3 side=shoulder-chest; side.z=0; side=Norm(side);
		float down=velocity.z<0.f?0.62f:0.36f;
		V3 d=direction*0.60f+side*0.28f+V3{0,0,-down};
		float len=Len(d);
		if(len>0.95f) d=d*(0.95f/len);
		return shoulder+d*reach;
	}
	// Repere anatomique derive des epaules et du tronc, pas de la direction du tir.
	// Les axes horizontaux servent a la protection ; le vecteur anterior 3D aux genoux.
	struct FallFrame
	{
		V3 forward,right,anterior;
		bool valid;
	};
	V3 Flat(V3 v) { v.z=0.f; return v; }
	FallFrame MakeFallFrame(V3 pelvis,V3 chest,V3 left,V3 right,V3 reference)
	{
		V3 spine=Norm(chest-pelvis),lateral=Norm(right-left);
		if(Len(spine)<0.5f||Len(lateral)<0.5f) return {};
		V3 anterior=Norm(Cross(spine,lateral));
		if(Len(anterior)<0.5f) return {};
		if(Len(reference)>0.5f&&Dot(anterior,reference)<0.f) anterior=anterior*-1.f;
		V3 f=Norm(Flat(anterior)),r=Norm(Flat(lateral));
		if(Len(f)<0.5f)
		{
			f=Norm(Flat(reference));
			if(Len(f)<0.5f&&Len(r)>0.5f) f=Norm(Cross(V3{0,0,1},r));
		}
		if(Len(f)<0.5f) return {};
		V3 orthogonal=Norm(Cross(f,V3{0,0,1}));
		if(Dot(orthogonal,r)<0.f) orthogonal=orthogonal*-1.f;
		return {f,orthogonal,anterior,true};
	}
	V3 FallDirection(V3 velocity,V3 lean,V3 fallback,float scale)
	{
		V3 v=Flat(velocity),l=Flat(lean);
		if(Len(v)>0.12f*scale) return Norm(v);
		if(Len(l)>0.05f) return Norm(l);
		if(velocity.z< -0.25f*scale) return {0,0,0}; // chute verticale : pas de faux deplacement lateral
		return Norm(Flat(fallback));
	}
	V3 LimitOffset(V3 v,float maxLen)
	{
		float len=Len(v);
		if(!std::isfinite(len)||!(maxLen>=0.f)) return {0,0,0};
		return len>maxLen&&len>0.f?v*(maxLen/len):v;
	}
	// Melange continu de trois reflexes : amortir devant, proteger la tete en arriere,
	// ou poser le bras du cote de la chute en gardant l'autre proche du visage.
	V3 DirectionalGuard(V3 shoulder,V3 head,const FallFrame& frame,V3 direction,int side,float reach,float pulse)
	{
		V3 out=frame.right*(side?1.f:-1.f),down={0,0,-1};
		if(!frame.valid||!(reach>0.f)||!Finite(shoulder)||!Finite(head)) return shoulder;
		direction=Norm(Flat(direction));
		float front=Unit(Dot(direction,frame.forward)),back=Unit(-Dot(direction,frame.forward));
		float nearWeight=Unit(Dot(direction,out)),farWeight=Unit(-Dot(direction,out));
		float guardWeight=Unit(0.88f*back+0.82f*farWeight);
		V3 guard=LimitOffset(head-shoulder+out*(0.14f*reach),0.84f*reach);
		V3 brace=(direction*(0.42f+0.20f*front+0.16f*nearWeight)+out*(0.26f+0.06f*nearWeight)+down*(0.62f-0.13f*back))*reach;
		brace=LimitOffset(brace,reach*0.94f);
		V3 offset=brace*(1.f-guardWeight)+guard*guardWeight;
		// Apres un choc, rapprocher les mains de leur cible sans verrouiller le bras.
		offset=offset*(1.f-0.12f*Unit(pulse));
		return shoulder+LimitOffset(offset,reach*0.95f);
	}
	V3 SmoothGuard(V3 previous,V3 desired,float dt,float pulse)
	{
		float alpha=1.f-expf(-(12.f+9.f*Unit(pulse))*fmaxf(0.f,dt));
		return previous+(desired-previous)*Unit(alpha);
	}
	// Intensite de la reponse des bras a une perte d'equilibre observee,
	// sans oscillateur autonome. Les vitesses sont normalisees par h et T0.
	bool ValidBalanceArms(const BalanceArmObservation& a)
	{
		return a.valid&&Finite(a.spine)&&Finite(a.angular)&&Finite(a.velocity)&&Finite(a.capture)&&
			std::isfinite(a.h)&&std::isfinite(a.t0)&&std::isfinite(a.imbalance)&&a.h>0.f&&a.t0>0.f;
	}
	float BalanceArmDemand(const BalanceArmObservation& a,bool stepping)
	{
		if(!ValidBalanceArms(a)) return 0.f;
		float tilt=Unit((Len(Flat(a.spine))-0.06f)/0.50f);
		float spin=Unit((Len(Flat(a.angular))*a.t0-0.12f)/1.20f);
		float drift=Unit((Len(Flat(a.velocity))*a.t0/a.h-0.12f)/0.75f);
		return fmaxf(Unit(a.imbalance),fmaxf(0.75f*tilt,fmaxf(0.8f*spin,fmaxf(0.65f*drift,stepping?0.45f:0.f))));
	}
	// Geste de contrepoids : la main prend une partie du mouvement de rotation
	// du tronc, et les bras alternent avec la jambe mobile. C'est une cible
	// musculaire, pas une annulation de moment angulaire ni une animation imposee.
	bool BalanceArmGoal(const BalanceArmObservation& a,V3 out,V3 forward,int side,int stepFoot,
		V3 stepTravel,float phase,float demand,float reach,V3& offset)
	{
		offset={};
		if(!ValidBalanceArms(a)||!Finite(out)||!Finite(forward)||!Finite(stepTravel)||
			!std::isfinite(phase)||!std::isfinite(demand)||!std::isfinite(reach)||reach<=0.f||side<0||side>1) return false;
		const V3 up={0,0,1};
		out=Norm(Flat(out));forward=Norm(Flat(forward));
		float sign=side?1.f:-1.f;
		if(Len(out)<0.5f) out=Norm(Cross(forward,up))*sign;
		if(Len(out)<0.5f) return false;
		forward=Norm(Cross(up,out))*sign;
		float risk=Unit(demand);
		V3 neutral=out*(0.24f+0.42f*risk)+forward*0.10f+up*(-0.60f+0.49f*risk);
		V3 rotation=LimitOffset(Flat(a.angular)*a.t0,1.2f);
		V3 v=neutral+Cross(rotation,neutral)*(0.55f*risk);
		v=v-Norm(Flat(a.capture))*(0.20f*Unit(a.imbalance));
		if(stepFoot>=0&&stepFoot<2)
		{
			float u=Unit(phase),travel=Unit(Len(Flat(stepTravel))/(0.45f*a.h));
			float swing=0.34f*4.f*u*(1.f-u)*travel*(side==stepFoot?-1.f:1.f);
			v=v+Norm(Flat(stepTravel))*swing;
		}
		// Eviter une cible qui traverse le thorax et laisser une marge de flexion.
		float lateral=Dot(v,out);
		if(lateral<0.08f) v=v+out*(0.08f-lateral);
		offset=LimitOffset(v,0.93f)*reach;
		return Finite(offset);
	}
	// Une cible intermediaire a deux segments : conserver le cote de flexion
	// deja present si le membre est franchement plie. Ne pas imposer de pose articulaire.
	bool BendTarget(V3 root,V3 joint,V3 end,V3 preferred,float a,float b,V3& target)
	{
		if(!(a>1e-4f&&b>1e-4f)||!Finite(root)||!Finite(joint)||!Finite(end)||!Finite(preferred)||
			!std::isfinite(a+b)) return false;
		V3 d=end-root; float distance=Len(d);
		if(!(distance>1e-4f)||distance>1.10f*(a+b)||distance<fabsf(a-b)*0.90f) return false;
		V3 axis=Norm(d);
		float len=fminf(a+b-1e-5f,fmaxf(fabsf(a-b)+1e-5f,distance));
		if(!(len>0.f)) return false;
		float along=(a*a+len*len-b*b)/(2.f*len);
		float height=sqrtf(fmaxf(0.f,a*a-along*along));
		V3 pole=preferred-axis*Dot(preferred,axis);
		V3 actual=joint-root-axis*Dot(joint-root,axis);
		if(Len(actual)>0.12f*fminf(a,b)&&(Len(pole)<1e-5f||Dot(actual,pole)<0.f)) pole=actual;
		pole=Norm(pole);
		if(Len(pole)<0.5f) return false;
		target=root+axis*along+pole*height;
		return Finite(target);
	}
	void GuideBend(const Body* b,int root,int joint,int end,V3 preferred,const float* length,float power,float dt,bool* touched)
	{
		if(!Dyn(b,root)||!Dyn(b,joint)||!Dyn(b,end)||root==joint||joint==end||root==end||!(power>0.f)) return;
		V3 goal;
		if(!BendTarget(BodyCenter(b[root].rb),BodyCenter(b[joint].rb),BodyCenter(b[end].rb),
			preferred,length[0],length[1],goal)) return;
		PullBody(b,joint,root,goal,12.f,5.f,1.f,0.22f*Unit(power),dt);
		touched[joint]=touched[root]=true;
	}
	bool CenterVelocity(const Body* b,int n,V3& velocity,float& mass)
	{
		mass=0.f; velocity={};
		for(int k=0;k<n;++k) if(Dyn(b,k))
		{
			float w=MassOf(b[k].rb); V3 v=Load3(b[k].rb,hk::kLinVelocity);
			if(!(w>0.f)||!Finite(v)) return false;
			mass+=w; velocity=velocity+v*w;
		}
		if(!(mass>0.f)||!std::isfinite(mass)||!Finite(velocity)) return false;
		velocity=velocity*(1.f/mass);
		return Finite(velocity);
	}

	// Projection des seules variations de vitesse produites par le controleur.
	// P = somme m*v ; L = somme I*w + r x m*v. Ne jamais annuler l'elan preexistant
	// d'un coup, la gravite ou les impulsions du solveur de contacts.
	V3 WorldInertia(UInt8* rb,V3 w)
	{
		V3 local=ToLocal(rb,w),inv=Load3(rb,hk::kInvInertia);
		return ToWorld(rb,{local.x/inv.x,local.y/inv.y,local.z/inv.z});
	}
	bool SolveTensor(const V3* columns,V3 rhs,V3& result)
	{
		float scale=fmaxf(Len(columns[0]),fmaxf(Len(columns[1]),Len(columns[2])));
		if(!(scale>0.f)||!std::isfinite(scale)||!Finite(rhs)) return false;
		V3 a=columns[0]*(1.f/scale),b=columns[1]*(1.f/scale),c=columns[2]*(1.f/scale);
		float det=Dot(a,Cross(b,c));
		if(!std::isfinite(det)||det<1e-7f) return false;
		result=V3{Dot(rhs,Cross(b,c)),Dot(rhs,Cross(c,a)),Dot(rhs,Cross(a,b))}*(1.f/(det*scale));
		return Finite(result);
	}
	// Portee issue de la geometrie capturee, pas des limites de contraintes
	// Havok. Seules les variations de vitesse du plugin peuvent etre reduites.
	struct ReachPair {int root,end;float length;};
	int BuildReachPairs(const MuscleTask& m,const Body* b,int n,UInt32 signature,ReachPair* pairs)
	{
		if(!signature||m.geometrySignature!=signature) return 0;
		int count=0,pelvis=PelvisOf(b,n);
		for(int s=0;s<2;++s)
		{
			int shoulder=FindBody(b,n,s?"Bip01 R UpperArm":"Bip01 L UpperArm");
			int hand=FindBody(b,n,s?"Bip01 R Hand":"Bip01 L Hand");
			int foot=FindBody(b,n,s?"Bip01 R Foot":"Bip01 L Foot");
			if(shoulder>=0&&hand>=0&&shoulder!=hand&&m.armReach[s]>0.f&&std::isfinite(m.armReach[s]))
				pairs[count++]={shoulder,hand,m.armReach[s]};
			if(pelvis>=0&&foot>=0&&pelvis!=foot&&m.legRest[s]>0.f&&std::isfinite(m.legRest[s]))
				pairs[count++]={pelvis,foot,m.legRest[s]};
		}
		return count;
	}
	bool LimitExtension(V3 root,V3 end,V3 rootV,V3 endV,float rootMass,float endMass,
		float length,float dt,V3& rootDelta,V3& endDelta)
	{
		if(!Finite(root)||!Finite(end)||!Finite(rootV)||!Finite(endV)||!Finite(rootDelta)||!Finite(endDelta)||
			!(rootMass>0.f&&endMass>0.f&&length>0.f&&dt>0.f&&dt<=0.05f)||
			!std::isfinite(rootMass+endMass+length)) return false;
		V3 axis=end-root;float distance=Len(axis);
		if(!(distance>1e-5f)||!std::isfinite(distance)) return false;
		axis=axis*(1.f/distance);
		float base=Dot(endV-rootV,axis),requested=Dot(endDelta-rootDelta,axis);
		// Petite marge : les centres de masse ne sont pas les pivots anatomiques.
		float allowed=fmaxf(0.f,(1.05f*length-distance)/dt-fmaxf(0.f,base));
		if(!std::isfinite(allowed)||!std::isfinite(requested)||requested<=allowed) return false;
		V3 correction=axis*(requested-allowed);
		float total=rootMass+endMass;
		// Correction centrale : moment orbital et quantite de mouvement conserves.
		V3 a=rootDelta+correction*(endMass/total),c=endDelta-correction*(rootMass/total);
		if(!Finite(a)||!Finite(c)) return false;
		rootDelta=a;endDelta=c;return true;
	}
	struct InternalMotion
	{
		struct Entry
		{
			float mass;
			V3 pos,v,w;
			V3 inertia[3];
		};
		Entry before[kMaxBodies];
		int count;
		V3 origin;
		bool valid;
		bool Capture(const Body* b,int n)
		{
			valid=false; count=0; origin={};
			if(n<2||n>kMaxBodies) return false;
			float total=0.f;
			const V3 axes[3]={{1,0,0},{0,1,0},{0,0,1}};
			for(int k=0;k<n;++k)
			{
				if(!Dyn(b,k)) return false; // les animations peuvent fournir un effort externe
				UInt8* rb=b[k].rb;
				V3 inv=Load3(rb,hk::kInvInertia);
				Entry& e=before[k];
				e.mass=MassOf(rb);e.pos=BodyCenter(rb);
				e.v=Load3(rb,hk::kLinVelocity);e.w=Load3(rb,hk::kAngVelocity);
				if(!(e.mass>0.f&&inv.x>0.f&&inv.y>0.f&&inv.z>0.f)||!Finite(inv)||
					!Finite(e.pos)||!Finite(e.v)||!Finite(e.w)) return false;
				M3 basis=RotOf(rb),localBasis=Tr(basis);
				for(int j=0;j<3;++j)
				{
					V3 local=MulV(localBasis,axes[j]);
					e.inertia[j]=MulV(basis,{local.x/inv.x,local.y/inv.y,local.z/inv.z});
					if(!Finite(e.inertia[j])) return false;
				}
				total+=e.mass;origin=origin+e.pos*e.mass;
			}
			if(!(total>0.f)||!std::isfinite(total)||!Finite(origin)) return false;
			origin=origin*(1.f/total);count=n;valid=true;
			return true;
		}
		V3 Spin(const Entry& e,V3 w) const
		{
			return e.inertia[0]*w.x+e.inertia[1]*w.y+e.inertia[2]*w.z;
		}
		bool Project(const Body* b,const bool* support,float maxDv,float maxDw,bool* touched,const ReachPair* pairs=nullptr,int pairCount=0,float dt=0.f)
		{
			if(!valid||!(maxDv>0.f&&maxDw>0.f)||!std::isfinite(maxDv+maxDw)) return false;
			V3 dv[kMaxBodies],dw[kMaxBodies],p={},l={},center={};
			float mass=0.f;
			bool changed=false;
			bool useSupport=false;
			if(support) for(int k=0;k<count;++k) if(support[k]) useSupport=true;
			for(int k=0;k<count;++k)
			{
				const Entry& e=before[k];
				dv[k]=Load3(b[k].rb,hk::kLinVelocity)-e.v;
				dw[k]=Load3(b[k].rb,hk::kAngVelocity)-e.w;
				if(!Finite(dv[k])||!Finite(dw[k])) return Restore(b);
				changed|=dv[k].x!=0.f||dv[k].y!=0.f||dv[k].z!=0.f||dw[k].x!=0.f||dw[k].y!=0.f||dw[k].z!=0.f;
				p=p+dv[k]*e.mass;
				l=l+Spin(e,dw[k])+Cross(e.pos-origin,dv[k]*e.mass);
				if(!useSupport||support[k]) {mass+=e.mass;center=center+e.pos*e.mass;}
			}
			if(!changed) return true;
			if(!Finite(p)||!Finite(l)||!(mass>0.f)||!std::isfinite(mass)||!Finite(center)) return Restore(b);
			center=center*(1.f/mass);
			V3 shift=p*(1.f/mass),angular=l-Cross(center-origin,p),tensor[3]={};
			const V3 axes[3]={{1,0,0},{0,1,0},{0,0,1}};
			for(int k=0;k<count;++k) if(!useSupport||support[k])
			{
				const Entry& e=before[k];V3 r=e.pos-center;
				for(int j=0;j<3;++j)
					tensor[j]=tensor[j]+e.inertia[j]+Cross(r,Cross(axes[j],r))*e.mass;
			}
			// I_orbital*w = r x (w x r).
			V3 omega={};
			if(Len(angular)>1e-7f&&!SolveTensor(tensor,angular,omega)) return Restore(b);
			for(int k=0;k<count;++k) if(!useSupport||support[k])
			{
				const Entry& e=before[k];
				dv[k]=dv[k]-shift-Cross(omega,e.pos-center);
				dw[k]=dw[k]-omega;
			}
			// Deux passes pour les jambes partageant le bassin. La correction
			// centrale conserve P et L deja projetes. Le plafond commun suit.
			if(pairs&&pairCount>0&&pairCount<=4)
				for(int pass=0;pass<2;++pass) for(int i=0;i<pairCount;++i)
				{
					int a=pairs[i].root,c=pairs[i].end;
					if(a<0||c<0||a>=count||c>=count||a==c) continue;
					const Entry& x=before[a],&y=before[c];
					LimitExtension(x.pos,y.pos,x.v,y.v,x.mass,y.mass,pairs[i].length,dt,dv[a],dv[c]);
				}
			float scale=1.f;
			for(int k=0;k<count;++k)
			{
				float v=Len(dv[k]),w=Len(dw[k]);
				if(!std::isfinite(v)||!std::isfinite(w)) return Restore(b);
				if(v>maxDv) scale=fminf(scale,maxDv/v);
				if(w>maxDw) scale=fminf(scale,maxDw/w);
			}
			// Un plafond commun conserve P et L, contrairement au plafonnement os par os.
			for(int k=0;k<count;++k)
			{
				const Entry& e=before[k];
				V3 v=e.v+dv[k]*scale,w=e.w+dw[k]*scale;
				if(!Finite(v)||!Finite(w)) return Restore(b);
			}
			for(int k=0;k<count;++k)
			{
				const Entry& e=before[k];
				V3 v=e.v+dv[k]*scale,w=e.w+dw[k]*scale;
				float* lv=&At<float>(b[k].rb,hk::kLinVelocity),*av=&At<float>(b[k].rb,hk::kAngVelocity);
				if(Len(v-Load3(b[k].rb,hk::kLinVelocity))>1e-6f||Len(w-Load3(b[k].rb,hk::kAngVelocity))>1e-6f) touched[k]=true;
				lv[0]=v.x;lv[1]=v.y;lv[2]=v.z;av[0]=w.x;av[1]=w.y;av[2]=w.z;
			}
			return true;
		}
		bool Restore(const Body* b)
		{
			for(int k=0;k<count;++k)
			{
				const Entry& e=before[k];float* lv=&At<float>(b[k].rb,hk::kLinVelocity),*av=&At<float>(b[k].rb,hk::kAngVelocity);
				lv[0]=e.v.x;lv[1]=e.v.y;lv[2]=e.v.z;av[0]=e.w.x;av[1]=e.w.y;av[2]=e.w.z;
			}
			return false;
		}
	};
	// Lissage du partage de force : la pose memorisee cede aux reflexes de chute.
	float BlendBehavior(float value,float target,float dt,float rate)
	{
		return Unit(value+(Unit(target)-value)*(1.f-expf(-fmaxf(0.f,rate*dt))));
	}

	// La pose et son amortissement doivent ceder ensemble au geste prioritaire.
	// Ne pas garder un frein fort sur une articulation que l'autre controleur
	// essaie de deplacer. Les valeurs sont des poids, pas des limites Havok.
	struct JointAuthority {float spring,damping;};
	JointAuthority StanceLegAuthority(float vital,float capacity,float yield)
	{
		float v=Unit(vital),y=Unit(yield);
		return {v*(1.f-0.65f*y),(0.15f+0.85f*v*sqrtf(Unit(capacity)))*(1.f-0.55f*y)};
	}
	JointAuthority PoseAuthority(bool arm,bool leg,float protection,bool stepping,float stepRelax,bool wound,float balance)
	{
		float p=Unit(protection),s=Unit(stepRelax),b=Unit(balance);
		JointAuthority a={1.f,1.f};
		if(arm)
		{
			a.spring*=1.f-0.8f*p;a.damping*=1.f-0.65f*p;
			if(wound) {a.spring*=0.35f;a.damping*=0.50f;}
			else {a.spring*=1.f-0.30f*b;a.damping*=1.f-0.25f*b;}
		}
		if(leg)
		{
			a.spring*=1.f-0.45f*p;a.damping*=1.f-0.35f*p;
			if(stepping) {a.spring*=s;a.damping*=0.30f+0.70f*s;}
		}
		return a;
	}
	// Gestes residuels alternes : chaque membre a une fenetre d'effort et de repos.
	// L'enveloppe s'annule aux transitions ; les cibles peuvent varier sans a-coup.
	struct FloorDrive {float effort,variant,curl;};
	FloorDrive GroundDrive(float elapsed,float duration,float interval,float seed,int side,float baseCurl)
	{
		FloorDrive d={0.f,0.f,Unit(baseCurl)};
		if(!(elapsed>=0.f&&elapsed<duration&&duration>0.f)||!std::isfinite(elapsed+duration+interval+seed)) return d;
		float period=Clamp(interval,0.30f,1.50f);
		float phase=elapsed/period+seed/6.2831853f+side*0.5f;
		float cycle=floorf(phase),u=phase-cycle;
		float envelope=u<0.74f?sinf(3.14159265f*u/0.74f):0.f;
		d.effort=envelope*envelope*(1.f-0.35f*Unit(elapsed/duration));
		d.variant=sinf(cycle*1.73f+seed+side*2.1f);
		d.curl=Clamp(baseCurl-d.effort*(0.08f+0.07f*(0.5f+0.5f*d.variant)),0.25f,0.90f);
		return d;
	}
	V3 GroundHandTarget(V3 shoulder,V3 chest,V3 pelvis,V3 anterior,float reach,const FloorDrive& drive)
	{
		if(!(reach>0.f)||!Finite(shoulder)||!Finite(chest)||!Finite(pelvis)) return shoulder;
		V3 out=Norm(shoulder-chest);
		// Sur le ventre, viser le cote du tronc plutot qu'un point sous le corps.
		if(anterior.z< -0.35f)
		{
			anterior.z=0.f;anterior=Norm(anterior);
			out.z=0.f;out=Norm(out);
		}
		float along=Clamp(0.38f+0.24f*drive.variant,0.10f,0.65f);
		V3 goal=chest+(pelvis-chest)*along+out*(0.25f*reach)+anterior*(0.16f*reach)+V3{0,0,0.05f*reach};
		// Ce plancher est un garde-fou geometrique, PAS une mesure de la surface.
		goal.z=fmaxf(goal.z,fminf(shoulder.z,chest.z)-0.08f*reach);
		return shoulder+LimitOffset(goal-shoulder,0.95f*reach);
	}

	// Rotation supplementaire bornee par rapport au tronc, et non au seul os
	// parent de la tete. Renoncer au regard derriere le dos plutot que tordre le cou.
	V3 HeadAim(V3 reference,V3 spine,V3 desired,float authority)
	{
		if(!Finite(reference)||!Finite(spine)||!Finite(desired)||!std::isfinite(authority)||authority<=0.f) return {};
		V3 up=Norm(spine),forward=Norm(reference-up*Dot(reference,up)),dir=Norm(desired);
		if(Len(up)<0.5f||Len(forward)<0.5f||Len(dir)<0.5f) return {};
		V3 right=Norm(Cross(forward,up)),horizontal=dir-up*Dot(dir,up);
		float len=Len(horizontal),yaw=0.f;
		if(len>1e-4f)
		{
			horizontal=horizontal*(1.f/len);
			float front=Dot(horizontal,forward);
			yaw=Clamp(atan2f(Dot(horizontal,right),front),-0.70f,0.70f)*Unit(1.f+front);
		}
		float pitch=Clamp(atan2f(Dot(dir,up),len),-0.38f,0.32f);
		V3 goal=(forward*cosf(yaw)+right*sinf(yaw))*cosf(pitch)+up*sinf(pitch);
		return TurnTo(forward,goal,0.85f)*Unit(authority);
	}
	int NeckForHead(const Body* b,int n,int head,int chest)
	{
		if(head<0||head>=n||!Dyn(b,head)) return -1;
		for(int p=b[head].parent,guard=0;p>=0&&p<n&&p!=chest&&guard<n;p=b[p].parent,++guard)
		{
			int parent=b[p].parent;
			if(parent>=0&&parent<n&&Dyn(b,p)&&Dyn(b,parent)&&b[p].name&&strstr(b[p].name,"Neck")) return p;
		}
		return -1;
	}
	float HeadShare(int k,int head,int neck)
	{
		if(head<0) return 0.f;
		if(k==head) return neck>=0?0.65f:1.f;
		return k==neck?0.35f:0.f;
	}
	// Phase deterministe par acteur et articulation, independante de rand() et
	// du nombre d'images. Integre une acceleration sinusoidale sur l'intervalle.
	float ElementPhase(UInt32 seed)
	{
		seed^=seed>>16;seed*=0x7feb352du;seed^=seed>>15;seed*=0x846ca68bu;seed^=seed>>16;
		return float(seed&0xFFFFu)*(6.28318530718f/65536.f);
	}
	V3 OscillationImpulse(UInt32 seed,float age,float dt,float gain)
	{
		if(!(age>=0.f&&dt>0.f&&dt<=0.05f&&gain>0.f)||!std::isfinite(age)||!std::isfinite(gain)) return {};
		float elapsed=fminf(age,dt),end=fmodf(age,1.f),phase=ElementPhase(seed);
		float v[3];
		for(int j=0;j<3;++j)
		{
			float w=6.28318530718f*(4.f+j),a=phase+2.0943951f*j;
			v[j]=(cosf(a+w*(end-elapsed))-cosf(a+w*end))/w;
		}
		V3 result=V3{v[0],v[1],v[2]}*(gain*34.641016f); // 60/sqrt(3)
		return Finite(result)?result:V3{0,0,0};
	}
	V3 FireDirection(UInt32 seed,float age,float interval)
	{
		if(!std::isfinite(age)||!std::isfinite(interval)||age<0.f) return {};
		float period=2.f*Clamp(interval,0.12f,2.f),phase=ElementPhase(seed);
		float t=6.28318530718f*fmodf(age,2.f*period)/period;
		float angle=phase+1.4f*sinf(t+phase)+0.55f*sinf(0.5f*t+phase);
		return Norm(V3{cosf(angle),sinf(angle),0.38f+0.32f*sinf(t+phase+1.2f)});
	}
	bool UpdateMuscle(MuscleTask& m, DWORD now)
	{
		if (!g_cfg.muscles || forms::LookupByID(m.refID) != m.ref) return false;
		if(m.dying&&!g_cfg.musclesOnDeath) return false;
		if(!m.dying&&!g_cfg.musclesOnKnockdown) return false;
		if(!g_cfg.creatureMuscles&&At<UInt8>(m.ref,form::kTypeID)==form::kType_Creature) return false;
		float age = (now - m.start) / 1000.f;
		if (age > m.duration) return false;
		SInt32 knocked=m.dying ? 0 : KnockedState(m.ref);
		if (!m.dying && (IsDead(m.ref) || !g_cfg.livingReactions || knocked < 0 || knocked >= 3)) return false;
		if (m.liveBalance && !g_cfg.livingBalance) return false;
		if(m.nativeTask&&(!g_cfg.nativeFeedback||!g_cfg.livingBalance||knocked!=0)) return false;
		if(!m.dying)
		{
			LiveGate gate=LivingGate(m,knocked);
			if(gate==LiveGate::Stop) return false;
			if(gate==LiveGate::Wait) {m.last=now;return now-m.start<=250;}
		}
		float dt = (now - m.last) / 1000.f;
		m.last = now;
		if (dt <= 0.f) return true;
		if(dt>0.05f) dt=0.05f;
		if(g_clock.discontinuity)
		{
			m.psi=PsiSample{};ResetMotionObservations(m,now);
			if(g_cfg.performanceLog) ++g_perf.gapSkips;
			return true;
		}
		if(!g_cfg.havokClock&&m.psi.initialized)
		{m.psi=PsiSample{};ResetMotionObservations(m,now);}

		Body b[kMaxBodies];
		int n = CollectBodies(m.ref, b);
		int chest = ChestOf(b, n);
		bool humanoid = IsHumanoid(b, n);
		int pelvis = PelvisOf(b, n);
		if (!Dyn(b,chest))
		{
			if(m.nativeTask && NativeFeedbackAvailable(m.ref,true) && g_cfg.pose)
			{
				int any=-1;
				for(int k=0;k<n;++k) if(Dyn(b,k)) { any=k; break; }
				if(any>=0)
				{
					if(m.awaitDynamic) {m.awaitDynamic=false;m.start=m.last=now;age=0.f;}
					float partDt=g_cfg.havokClock?SamplePhysicsDelta(m,b[any].rb):dt;
					float authority=g_cfg.adaptiveDeaths?LivingEnvelope(age,m.duration):1.f;
					if(partDt>0.f&&authority>0.f&&!UpdatePartialFeedback(m,b,n,partDt,authority)) return false;
					return true;
				}
			}
			return m.awaitDynamic && now-m.start<=250;
		}
		if (m.nativeTask && !NativeFeedbackAvailable(m.ref,true)) return false;
		UInt32 skeletonSignature=BodySignature(b,n);
		if((m.hasPose&&(m.poseCount!=n||m.poseSignature!=skeletonSignature))||
			(m.geometrySignature&&m.geometrySignature!=skeletonSignature))
		{
			if(!m.dying) return false; // l'animation ou le squelette a change : rendre la main
			m.hasPose=false; m.h0=0.f; m.liveBalance=false; m.recovery=false;
			m.bodyScale=m.reach=0.f; m.armReach[0]=m.armReach[1]=m.legRest[0]=m.legRest[1]=0.f;
			m.kneeYield[0]=m.kneeYield[1]=0.f;m.stanceObserved=false;m.stanceInterrupted=false;m.stanceVital=0.f;
			memset(m.armSegments,0,sizeof(m.armSegments)); memset(m.legSegments,0,sizeof(m.legSegments));
			m.reflex=FallReflex{}; m.guardInitialized[0]=m.guardInitialized[1]=false;
			m.floorTargetInitialized[0]=m.floorTargetInitialized[1]=false;
			m.predictedImpactValid=false;m.nextImpactProbe=0;m.headDriveLocal={};m.stepAnchor={};
			m.creatureFeetCount=0;m.creatureHeight=0.f;m.creatureProbeTime=0.f;
			memset(m.creatureObservation,0,sizeof(m.creatureObservation));
			ResetMotionObservations(m,now);
			CaptureLimbLengths(m,b,n,skeletonSignature);
			if(m.death.upTime>age) { if(m.dying) m.duration-=m.death.upTime-age; m.death.upTime=age; m.stepFoot=-1; }
		}
		if (m.awaitDynamic)
		{
			m.awaitDynamic=false; m.start=m.last=now; age=0.f;
		}
		// Un acteur renverse ne doit plus essayer de marcher avec l'ancien controleur debout.
		if(m.liveBalance && (!Dyn(b,pelvis)||!Dyn(b,FindBody(b,n,"Bip01 L Foot"))||!Dyn(b,FindBody(b,n,"Bip01 R Foot"))
			||!Dyn(b,FindBody(b,n,"Bip01 L Calf"))||!Dyn(b,FindBody(b,n,"Bip01 R Calf"))))
		{ m.liveBalance=false; m.death.upTime=0.f; }
		if (g_cfg.havokClock)
		{
			float physicsDt=SamplePhysicsDelta(m,b[chest].rb);
			if (physicsDt==0.f) return true;
			if (physicsDt>0.f) dt=physicsDt;
			else dt=0.f;
			if(dt<=0.f) return true; // premier echantillon, recalage ou monde indisponible
		}
		else m.psi.initialized=false;

		if(g_cfg.adaptiveDeaths&&humanoid&&!m.nativeTask&&!m.geometrySignature) CaptureLimbLengths(m,b,n,skeletonSignature);
		float observationDt=g_cfg.havokClock?dt:fmaxf(dt,g_clock.observationDt);
		// force. Chute : pleine puis decroissante. Mort, en trois temps : debout (stand / stumble) a pleine force,
		// chute ou les muscles lachent, puis au sol (writhe) avec une force faible qui s'eteint.
		float t = age / fmaxf(0.001f,m.duration);
		float standT = (m.dying || m.liveBalance) ? m.death.upTime : 0.f;
		bool legs = (m.dying || m.liveBalance) && m.h0 > 0.f && humanoid; // humain mort debout : modele de jambes, chute mesuree
		bool adaptiveReflex=(m.dying||(!m.nativeTask&&knocked>0))&&g_cfg.adaptiveDeaths&&humanoid&&!m.death.element&&!m.death.explosion;
		V3 observed={}; float observedMass=0.f;bool observedValid=false;
		if(adaptiveReflex)
		{
			if(!(m.bodyScale>0.f)) CaptureLimbLengths(m,b,n);
			if((observedValid=CenterVelocity(b,n,observed,observedMass)))
				m.reflex.Observe(observed,observedMass,GravityOf(b[chest].rb),m.bodyScale,observationDt,age>=standT&&!m.floor.entered);
			else m.reflex=FallReflex{};
		}
		else m.reflex=FallReflex{};

		// debut de la chute : il tombe du cote ou il part vraiment (vitesse, sinon inclinaison du dos)
		if (legs && age >= standT && !m.fell)
		{
			m.fell = true;
			V3 v = Load3(b[chest].rb, hk::kLinVelocity);
			v.z = 0.f;
			V3 lean = pelvis >= 0 ? BodyCenter(b[chest].rb) - BodyCenter(b[pelvis].rb) : V3{0, 0, 0};
			lean.z = 0.f;
			float T0 = sqrtf(m.h0 / Len(GravityOf(b[chest].rb)));
			if (Len(v) > 0.15f * m.h0 / T0) m.fallDir = Norm(v);
			else if (Len(lean) > 0.05f * m.h0) m.fallDir = Norm(lean);
		}
		// Mesure avant les propres impulsions de cette image.
		bool landingActive=m.dying&&adaptiveReflex&&age>=standT;
		float landingH=m.h0>0.f?m.h0:m.bodyScale;
		V3 landingGravity=landingActive?GravityOf(b[chest].rb):V3{};
		float landingG=Len(landingGravity);
		LandingMotion landingMotion=landingActive&&observedValid?MeasureLandingMotion(b,n,chest,observed):LandingMotion{};
		bool landingSupport=landingActive&&g_cfg.terrainAware&&(HasSupportContact(b,n,b[chest].rb)||
			(pelvis>=0&&HasSupportContact(b,n,b[pelvis].rb)));
		if(landingActive&&landingMotion.valid&&landingH>0.f&&landingG>0.f&&landingGravity.z<-0.5f*landingG)
		{
			ObserveLanding(m.landing,b,n,skeletonSignature,landingMotion,landingGravity,landingH,observationDt,landingSupport,g_cfg.terrainAware);
			RememberLanding(m.landing,b,n,skeletonSignature,observed);
		}
		else m.landing={};
		// Les morts adaptatives ne passent au sol que si la posture et la vitesse le permettent.
		bool adaptiveFloor=m.dying&&m.death.writhe&&g_cfg.adaptiveDeaths&&!m.death.element&&!m.death.explosion;
		bool floorActive=false;
		if(adaptiveFloor&&age>=standT)
		{
			if(!(m.bodyScale>0.f)) CaptureLimbLengths(m,b,n);
			float h=m.h0>0.f?m.h0:m.bodyScale;
			V3 c=BodyCenter(b[chest].rb),v=Load3(b[chest].rb,hk::kLinVelocity);
			float low=c.z;
			for(int k=0;k<n;++k)
			{
				float z=BodyCenter(b[k].rb).z;
				if(std::isfinite(z)&&z<low) low=z;
			}
			// Les contacts natifs ne sont lus que si le joueur active TerrainAware.
			bool support=landingActive?landingSupport:g_cfg.terrainAware&&(HasSupportContact(b,n,b[chest].rb)||(pelvis>=0&&HasSupportContact(b,n,b[pelvis].rb)));
			floorActive=m.floor.Observe(observationDt,h,Len(GravityOf(b[chest].rb)),c.z-low,Len(v),
				Len(Load3(b[chest].rb,hk::kAngVelocity)),v.z,support,g_cfg.terrainAware);
			if(!m.floor.entered)
			{
				if(age-standT>=0.18f&&floorActive)
				{
					m.floor.entered=true; m.floor.started=age;
					m.fallTime=age-standT; m.duration=age+g_cfg.writheTime;
					if(g_cfg.verbose) Log("Agonie de %08X : au sol apres %.2f s",m.refID,age-standT);
				}
				else
				{
					if(!ExtendFall(age,standT,g_cfg.muscleDeathTime)) return false;
					m.duration=standT+fminf(6.f,fmaxf(3.f,g_cfg.muscleDeathTime+1.5f))+g_cfg.writheTime;
				}
			}
		}
		// Mode historique : detection simple pour les profils non adaptatifs.
		if (!adaptiveFloor&&m.dying && legs && m.fell && age - standT > 0.25f && age - standT < m.fallTime)
		{
			float T0 = sqrtf(m.h0 / Len(GravityOf(b[chest].rb)));
			if (BodyCenter(b[chest].rb).z - m.groundZ < 0.4f * m.h0
				&& Len(Load3(b[chest].rb, hk::kLinVelocity)) < 0.4f * m.h0 / T0)
			{
				m.fallTime = age - standT;
				m.duration = age + (m.death.writhe ? g_cfg.writheTime : 0.f);
			}
		}
		float fallEnd=standT+m.fallTime;
		bool writhing=m.dying&&m.death.writhe&&(adaptiveFloor?(m.floor.entered&&floorActive):age>=fallEnd);
		// Si le corps quitte de nouveau le sol, suspendre les gestes au sol, sans relancer leur duree.
		bool airborneAfterFloor=adaptiveFloor&&m.floor.entered&&!floorActive;
		float strength;
		if(!m.dying) strength=g_cfg.adaptiveDeaths?LivingEnvelope(age,m.duration):(t<0.6f?1.f:(1.f-t)/0.4f);
		else if (age < standT) strength = 1.f;
		else if (airborneAfterFloor) strength=0.f;
		else if (!writhing)
		{
			float floor = m.death.writhe ? g_cfg.writheStrength : 0.f;
			strength=1.f-(1.f-floor)*Unit((age-standT)/fmaxf(0.001f,fallEnd-standT));
		}
		else strength = g_cfg.writheStrength * (1.f - (age - fallEnd) / (g_cfg.writheTime > 0.f ? g_cfg.writheTime : 1.f));
		strength=Unit(strength);
		if(landingActive&&adaptiveFloor&&m.floor.entered)
		{
			float scale=sqrtf(fmaxf(0.f,landingH*landingG));
			float t0=landingG>0.f?sqrtf(fmaxf(0.f,landingH)/landingG):0.f;
			bool quiet=landingMotion.valid&&scale>0.f&&t0>0.f&&
				landingMotion.peakSpeed<0.12f*scale&&landingMotion.peakSpin*t0<0.65f;
			float residual=GroundResidualWeight(m.floorRest,age-m.floor.started,g_cfg.writheTime,observationDt,floorActive,quiet);
			if(residual<=0.f) return false;
			if(writhing) strength=Unit(g_cfg.writheStrength)*residual;
		}
		if(landingActive&&!writhing) strength*=1.f-0.65f*Unit(m.landing.roll);
		if(airborneAfterFloor)
		{
			m.floorBlend=0.f;
			m.floorTargetInitialized[0]=m.floorTargetInitialized[1]=false;
			for(int side=0;side<2;++side) if(m.grip[side].other) ReleaseGrip(m.grip[side],now);
			return true; // pas de gestes residuels, ni reprise de leur minuterie
		}
		if(!m.dying&&strength<=0.f) return true;
		if(landingActive&&writhing&&strength<=1e-5f) return false;
		bool fatigueActive=m.dying&&g_cfg.adaptiveDeaths&&humanoid&&!m.death.element&&!m.death.explosion;
		if(fatigueActive)
		{
			float size=m.h0>0.f?m.h0:m.bodyScale;
			float t0=sqrtf(fmaxf(0.01f,size)/Len(GravityOf(b[chest].rb)));
			UpdateFatigue(m,b,n,dt,t0,skeletonSignature);
		}
		bool touched[kMaxBodies] = {};
		InternalMotion internal={};
		// Les saisies externes et les corps encore animes ne sont pas un systeme ferme.
		bool conservative=(m.dying||!m.nativeTask)&&g_cfg.adaptiveDeaths&&!(g_cfg.terrainAware&&g_cfg.braceEnvironment&&g_cfg.gripEnvironment);
		bool creatureSupports[kMaxBodies]={};
		if(conservative) internal.Capture(b,n);
		int elem=m.death.element;
		if(elem!=kElem_None) m.elementClock+=dt;
		// projete par une explosion : tant qu'il vole vite, bras en moulinet et jambes qui pedalent
		bool flying = m.death.explosion && age < g_cfg.flyTime
			&& Len(Load3(b[chest].rb, hk::kLinVelocity)) > g_cfg.flyMinSpeed;

		// 4. feu : toutes les fFlailTimer s, chaque main repart vers un autre endroit du corps (elle tape les
		//    flammes) et les jambes donnent un coup au hasard
		if(elem==kElem_Fire&&g_cfg.adaptiveDeaths)
		{
			// Cibles continues dans le repere du tronc ; les jambes oscillent par
			// couples internes bornes, au lieu de recevoir des coups aleatoires.
			UInt8* torso=b[chest].rb;
			for(int s=0;s<2;++s)
				m.flail[s]=ToWorld(torso,FireDirection(m.refID^(0x9e3779b9u*(s+1)),m.elementClock,g_cfg.flailTimer));
			int kick[8],nk=0;
			if(humanoid)
			{
				for(const char* leg:{"Bip01 L Calf","Bip01 R Calf"})
					if((kick[nk]=FindBody(b,n,leg))>=0) ++nk;
			}
			else nk=LimbEnds(b,n,chest,kick,8);
			for(int j=0;j<nk;++j)
			{
				int k=kick[j],p=b[k].parent;
				if(p<0||p>=n||!Dyn(b,k)||!Dyn(b,p)) continue;
				float gain=fmaxf(0.f,g_cfg.fireLegKick);
				if(!(gain>0.f)||!std::isfinite(gain)) continue;
				V3 want=ToWorld(torso,FireDirection(m.refID^(0x85ebca6bu*(k+1)),m.elementClock,g_cfg.flailTimer))*gain;
				V3 rel=Load3(b[k].rb,hk::kAngVelocity)-Load3(b[p].rb,hk::kAngVelocity);
				V3 dw=(want-rel)*((1.f-expf(-8.f*dt))*strength);
				float mag=Len(dw),cap=gain*dt*60.f;
				if(!std::isfinite(mag)||!std::isfinite(cap)||mag<1e-6f) continue;
				if(mag>cap) dw=dw*(cap/mag);
				if(ApplyRelativeAngularChange(b[k].rb,b[p].rb,dw)) touched[k]=touched[p]=true;
			}
		}
		else if(elem==kElem_Fire&&now>=m.nextFlail)
		{
			m.nextFlail = now + (DWORD)(g_cfg.flailTimer * 1000.f);
			for (V3& f : m.flail) f = Norm(RandomDir() + V3{0, 0, 0.6f});
			// humain : les mollets ; creature : le bout de chaque membre (pattes, queue, pinces...)
			int kick[8];
			int nk = 0;
			if (humanoid)
			{
				for (const char* leg : {"Bip01 L Calf", "Bip01 R Calf"})
					if ((kick[nk] = FindBody(b, n, leg)) >= 0) ++nk;
			}
			else nk = LimbEnds(b, n, chest, kick, 8);
			for (int j = 0; j < nk; ++j)
			{
				int k = kick[j];
				if (!hk::IsDynamic(At<UInt8>(b[k].rb, hk::kMotionType))) continue;
				AddAngVel(b[k].rb, RandomDir() * (g_cfg.fireLegKick * strength));
				touched[k] = true;
			}
		}

		// 5. electricite : oscillations de phase continue, sans impulsion
		// additionnelle du seul fait que le framerate augmente.
		if(elem==kElem_Shock)
		{
			if(g_cfg.adaptiveDeaths)
			{
				for(int k=0;k<n;++k)
				{
					int p=b[k].parent;
					if(p<0||p>=n||!Dyn(b,k)||!Dyn(b,p)) continue;
					V3 dw=OscillationImpulse(m.refID^(0x9e3779b9u*(k+1)),m.elementClock,dt,g_cfg.shockShake*strength);
					if(Len(dw)>1e-6f&&ApplyRelativeAngularChange(b[k].rb,b[p].rb,dw)) touched[k]=touched[p]=true;
				}
			}
			else
			{
				float shake=g_cfg.shockShake*strength*(dt*60.f);
				for(int k=0;k<n;++k)
				{
					if(!Dyn(b,k)) continue;
					AddAngVel(b[k].rb,RandomDir()*shake);
					touched[k]=true;
				}
			}
		}

		// 6. moulinet : les bras tournent autour de l'axe lateral, les jambes pedalent (en sens oppose l'une de
		//    l'autre) ; l'effort inverse va sur la poitrine
		if (flying)
		{
			V3 axis = Norm(Cross(m.fallDir, V3{0, 0, 1}));
			// humain : bras et cuisses ; creature : chaque membre qui part du tronc, un sur deux en sens inverse
			int limb[8];
			float spin[8];
			int nl = 0;
			if (humanoid)
			{
				const char* names[4] = {"Bip01 L UpperArm", "Bip01 R UpperArm", "Bip01 L Thigh", "Bip01 R Thigh"};
				const float dirs[4] = {1.f, 1.f, 1.f, -1.f};
				for (int l = 0; l < 4; ++l)
					if ((limb[nl] = FindBody(b, n, names[l])) >= 0) spin[nl++] = dirs[l];
			}
			else
			{
				nl = LimbRoots(b, n, chest, pelvis, limb, 8);
				for (int l = 0; l < nl; ++l) spin[l] = (l & 1) ? -1.f : 1.f;
			}
			UInt8* c = b[chest].rb;
			for (int l = 0; l < nl; ++l)
			{
				int k = limb[l];
				if (!hk::IsDynamic(At<UInt8>(b[k].rb, hk::kMotionType))) continue;
				V3 want = axis * (g_cfg.windmillSpeed * spin[l]);
				V3 rel = Load3(b[k].rb, hk::kAngVelocity) - Load3(c, hk::kAngVelocity);
				V3 dw = (want - rel) * ((1.f - powf(0.8f, dt * 60.f)) * strength);
				if(!ApplyRelativeAngularChange(b[k].rb,c,dw)) continue;
				touched[k] = touched[chest] = true;
			}
		}

		// 0. Agonie debout, facon Euphoria : il essaie de tenir debout.
		//    Humain : modele de jambes, retenue, pas, perte d'equilibre (BalanceHumanoid).
		//    Creature : modele simple (le haut du corps est soulage de son poids et tenu droit).
		bool upright = age < standT;
		float vital = 0.f; // forces qui restent pendant l'agonie : 1 pendant 70 % du temps, puis jusqu'a 0
		if (upright)
		{
			float hold=standT*(m.dying&&g_cfg.adaptiveDeaths?m.death.motion.hold:0.7f);
			vital=m.liveBalance?(g_cfg.adaptiveDeaths?strength:1.f):(age<hold?1.f:1.f-(age-hold)/(standT-hold));
			if(m.dying&&legs&&g_cfg.adaptiveDeaths&&!m.death.element&&!m.death.explosion)
			{
				vital=StandVitality(age,standT,m.death.motion.hold);
				if(m.stanceObserved) vital=fminf(vital,m.stanceVital);
			}
		}
		else if(m.stanceObserved&&m.dying&&g_cfg.adaptiveDeaths)
		{
			// Fin naturelle de l'agonie : aucune reprise de force dans la chute.
			// Si la perte d'equilibre a ecourte le maintien, conserver le niveau
			// atteint et le laisser diminuer, sans reappliquer le controleur debout.
			m.stanceVital=m.stanceInterrupted?fminf(m.stanceVital,Unit(1.f-(age-standT)/0.25f)):0.f;
		}
		if(upright&&!m.dying&&!legs) {upright=false;m.death.upTime=0.f;}
		if (upright && legs)
		{
			const char* why = "";
			if (!BalanceHumanoid(m, b, n, chest, pelvis, age, dt, vital, now, touched, why))
			{
				// il a perdu l'equilibre : la chute commence maintenant, pas a heure fixe
				if (m.dying) m.duration -= m.death.upTime - age;
				if(m.stanceObserved&&m.dying&&g_cfg.adaptiveDeaths) m.stanceInterrupted=true;
				m.death.upTime = age;
				upright = false;
				m.stepFoot = -1;m.stepAnchor={};
				if (g_cfg.verbose)
					Log("Agonie de %08X : tombe apres %.1f s et %d pas (%s)", m.refID, age, m.steps, why);
			}
		}
		else if(upright&&!humanoid&&((m.dying&&g_cfg.adaptiveDeaths)||(g_cfg.creatureSupport&&g_cfg.terrainAware)))
		{
			if(!CreatureContactSupport(m,b,n,chest,vital,dt,touched,g_cfg.creatureSupport&&g_cfg.terrainAware,creatureSupports,skeletonSignature,observationDt))
			{
				if(m.dying) m.duration-=m.death.upTime-age;
				m.death.upTime=age;upright=false;
				if(g_cfg.verbose) Log("Agonie creature %08X : appuis perdus ou inconnus",m.refID);
			}
		}
		else if(upright&&m.dying&&g_cfg.adaptiveDeaths)
		{
			// Pas de secours anti-gravite pour un squelette humain incomplet.
			m.duration-=m.death.upTime-age;m.death.upTime=age;upright=false;
		}
		else if (upright)
		{
			float support = g_cfg.balanceSupport * vital;
			V3 g = GravityOf(b[chest].rb);
			int ends[16];
			int ne = LimbEnds(b, n, chest, ends, 16);
			for (int k = 0; k < n; ++k)
			{
				if (!Dyn(b, k)) continue;
				bool end = false;
				for (int j = 0; j < ne; ++j) end |= ends[j] == k;
				if (end) continue; // les bouts des membres (pattes) ne sont pas portes : ils restent au sol
				AddLinVel(b[k].rb, g * (-support * dt));
				touched[k] = true;
			}
			if (Dyn(b, pelvis) && pelvis != chest)
			{
				// un quadrupede a le dos a plat : on freine la rotation de son tronc (il garde l'inclinaison qu'il
				// avait), on ne le redresse pas vers la verticale
				V3 wNow = (Load3(b[chest].rb, hk::kAngVelocity) + Load3(b[pelvis].rb, hk::kAngVelocity)) * 0.5f;
				V3 dw = wNow * (-Clamp(dt * 10.f, 0.f, 1.f) * vital);
				AddAngVel(b[chest].rb, dw);
				AddAngVel(b[pelvis].rb, dw);
				float brake = Clamp(dt * 1.5f, 0.f, 1.f);
				for (int part : {chest, pelvis})
				{
					V3 v = Load3(b[part].rb, hk::kLinVelocity);
					AddLinVel(b[part].rb, V3{-v.x, -v.y, 0.f} * brake);
				}
				touched[chest] = touched[pelvis] = true;
			}
		}

		bool adaptiveCoordination=(m.dying||(!m.nativeTask&&knocked>0))&&g_cfg.adaptiveDeaths&&humanoid&&elem==kElem_None&&!m.death.explosion;
		if(adaptiveCoordination)
		{
			m.protectionBlend=BlendBehavior(m.protectionBlend,!upright&&!writhing?1.f:0.f,dt,10.f);
			m.floorBlend=BlendBehavior(m.floorBlend,writhing?1.f:0.f,dt,8.f);
		}
		else m.protectionBlend=m.floorBlend=0.f;

		bool adaptiveGround=writhing&&adaptiveCoordination&&m.floor.entered;
		FloorDrive floorDrive[2]={};
		if(adaptiveGround)
		{
			for(int s=0;s<2;++s) floorDrive[s]=GroundDrive(age-m.floor.started,g_cfg.writheTime,g_cfg.writheTimer,m.death.motion.phase,s,m.death.motion.floorCurl);
		}
		else m.floorTargetInitialized[0]=m.floorTargetInitialized[1]=false;

		// 7. au sol (writhe) : toutes les fWritheTimer s, les mains changent d'endroit pres du ventre, les jambes se
		//    replient ; une creature agite doucement le bout de ses membres
		if (writhing && !adaptiveGround && now >= m.nextFlail)
		{
			m.nextFlail = now + (DWORD)(g_cfg.writheTimer * 1000.f);
			for (V3& f : m.flail) f = Norm(RandomDir() + V3{0, 0, -0.3f});
			if (!humanoid)
			{
				int ends[8];
				int ne = LimbEnds(b, n, chest, ends, 8);
				for (int j = 0; j < ne; ++j)
				{
					if (!hk::IsDynamic(At<UInt8>(b[ends[j]].rb, hk::kMotionType))) continue;
					AddAngVel(b[ends[j]].rb, RandomDir() * (g_cfg.fireLegKick * 0.3f * strength));
					touched[ends[j]] = true;
				}
			}
		}
		if (writhing && humanoid && Dyn(b,pelvis))
		{
			V3 pel = BodyCenter(b[pelvis].rb);
			const char* feet[2]={"Bip01 L Foot","Bip01 R Foot"};
			for(int s=0;s<2;++s)
			{
				int k=FindBody(b,n,feet[s]);
				if (k < 0 || !hk::IsDynamic(At<UInt8>(b[k].rb, hk::kMotionType))) continue;
				float curl=adaptiveGround?floorDrive[s].curl:g_cfg.adaptiveDeaths?m.death.motion.floorCurl:0.6f;
				V3 offset=BodyCenter(b[k].rb)-pel;
				V3 target=pel+offset*curl;
				if(g_cfg.adaptiveDeaths&&m.legRest[s]>0.f)
				{
					float radius=CurlRadius(m.legRest[s],curl);
					if(Len(offset)<=radius) continue; // ne pas etendre une jambe deja repliee
					target=pel+Norm(offset)*radius;
				}
				float pull=strength*g_cfg.writhePull*(adaptiveCoordination?m.floorBlend*LegCapacity(m,s):1.f);
				if(adaptiveGround) PullAdaptiveLimb(b,k,pelvis,target,pull*floorDrive[s].effort,dt,m.legRest[s]);
				else PullHand(b,k,pelvis,target,pull,dt);
				touched[k] = touched[pelvis] = true;
			}
		}

		// La preparation du relever est exclusive : ni maintien d'une ancienne pose
		// ni reflexe de chute ne doit concurrencer le membre qui prend appui.
		if(!m.dying&&m.recovery&&g_cfg.recoveryAssist&&g_cfg.terrainAware&&humanoid&&
			!upright&&!flying&&elem==kElem_None&&(knocked==1||knocked==2)&&age>0.35f)
		{
			bool assisted=RecoverHumanoid(m,b,n,chest,pelvis,dt,now,touched);
			if(m.duration<=0.f) return false;
			if(assisted&&internal.valid)
			{
				float g=Len(GravityOf(b[chest].rb));
				internal.Project(b,nullptr,10.f*g*dt,6.f*dt*60.f,touched);
			}
			if(assisted) for(int k=0;k<n;++k) if(touched[k]) Wake(b[k].rb);
			return true; // attendre aussi sans appliquer les muscles generiques
		}

		// 1. muscles des articulations.
		//    Agonie (pose photographiee) : chaque articulation est un muscle qui ramene l'os vers sa rotation de la
		//    pose debout par rapport a son parent (ressort amorti : force fPoseStrength, amortissement fPoseDamping).
		//    Les jambes sont plus fortes (elles portent le corps) et faiblissent avec les forces (vital) : a la fin
		//    de l'agonie les genoux plient et il s'affaisse. La jambe qui fait un pas est relachee. Pendant la chute,
		//    une petite part de la pose reste (fFallPose). Sinon : simple raideur (la rotation relative est freinee).
		//    L'effort est partage entre les deux os selon leur inertie : rien ne tourne « tout seul ».
		bool posing = m.hasPose && m.poseCount == n && m.poseSignature == skeletonSignature && !writhing && !flying && elem == kElem_None && g_cfg.pose;
		float poseScale=upright?(m.dying?0.25f+0.75f*vital:vital):(m.dying?g_cfg.fallPose*strength:m.livePose?0.35f*strength:0.f);
		bool stanceControl=adaptiveCoordination&&m.dying&&legs&&m.stanceObserved;
		if(stanceControl&&upright) poseScale=StandPoseScale(vital,g_cfg.fallPose);
		// il regarde celui qui lui tire dessus (pas apres une balle dans la tete)
		int headIdx = -1;
		V3 lookDir = {0, 0, 0};
		if (posing && upright && legs && g_cfg.headLook > 0.f && !m.death.headWound)
		{
			void* attacker = m.death.attackerID ? forms::LookupByID(m.death.attackerID) : nullptr;
			int h = FindBody(b, n, "Bip01 Head");
			if (attacker && IsActor(attacker) && attacker != m.ref && h >= 0)
			{
				V3 eyes = Load3(attacker, refr::kPos) * hk::kGameToHavok + V3{0.f, 0.f, 1.7f * m.h0};
				lookDir = Norm(eyes - BodyCenter(b[h].rb));
				if (Len(lookDir) > 0.5f) headIdx = h;
			}
		}
		int neckIdx=-1;
		V3 headDrive={};
		if(adaptiveCoordination&&posing&&!m.death.headWound&&Dyn(b,pelvis))
		{
			int h=FindBody(b,n,"Bip01 Head");
			if(h>=0&&Dyn(b,h)&&b[h].parent>=0&&b[h].parent<n&&Dyn(b,b[h].parent))
			{
				V3 forward=ToWorld(b[chest].rb,m.chestForwardLocal);
				V3 spine=Norm(BodyCenter(b[chest].rb)-BodyCenter(b[pelvis].rb)),goal={};
				if(headIdx==h&&upright) goal=HeadAim(forward,spine,lookDir,g_cfg.headLook*vital);
				else if(!upright)
					goal=HeadAim(forward,spine,forward-spine*0.28f,0.65f*m.protectionBlend);
				V3 local=ToLocal(b[chest].rb,goal);
				m.headDriveLocal=SmoothGuard(m.headDriveLocal,local,dt,0.f);
				headDrive=LimitOffset(ToWorld(b[chest].rb,m.headDriveLocal),0.85f);
				headIdx=h;neckIdx=NeckForHead(b,n,h,chest);
			}
			else {m.headDriveLocal={};headIdx=-1;}
		}
		else m.headDriveLocal={};
		int wound=m.death.grab?FindBody(b,n,m.death.wound):-1;
		bool adaptiveArms=adaptiveCoordination&&m.dying&&upright&&legs;
		bool balanceArmsActive=adaptiveArms&&g_cfg.balanceArms>0.f&&ValidBalanceArms(m.balanceArmSample);
		if(balanceArmsActive)
			m.balanceArmDemand=BlendBehavior(m.balanceArmDemand,BalanceArmDemand(m.balanceArmSample,m.stepFoot>=0),dt,10.f);
		else
		{
			m.balanceArmDemand=0.f;
			m.balanceArmInitialized[0]=m.balanceArmInitialized[1]=false;
		}
		float armAuthority[2]={};
		if(balanceArmsActive)
		{
			for(int side=0;side<2;++side)
			{
				if(wound>=0&&side==m.death.grabHand) {m.balanceArmInitialized[side]=false;continue;}
				armAuthority[side]=m.balanceArmDemand*Unit(g_cfg.balanceArms/0.6f)*ArmCapacity(m,side)*vital;
			}
		}
		bool flinch=now<m.flinchUntil;
		for (int k = 0; k < n; ++k)
		{
			int p = b[k].parent;
			if (p < 0 || p>=n) continue;
			UInt8* ck = b[k].rb;
			UInt8* cp = b[p].rb;
			if (!Dyn(b, k) || !Dyn(b, p)) continue;
			const char* nm = b[k].name ? b[k].name : "";
			bool headPart = strstr(nm, "Head") || strstr(nm, "Neck");
			if (posing && poseScale > 0.f)
			{
				bool leg = IsLegBone(nm), arm = IsArmBone(nm);
				int side = SideOf(nm);
				float mul = leg ? g_cfg.legStrength : arm ? g_cfg.armStrength : headPart ? g_cfg.neckStrength : g_cfg.spineStrength;
				if (headPart && m.death.headWound && (upright||adaptiveCoordination)) mul *= 0.1f;     // touche a la tete : elle ballotte
				if (leg && upright && !stanceControl) mul *= vital;             // mode historique
				if (leg && side >= 0) mul *= m.legPower[side];                 // jambe touchee
				if (arm && side >= 0) mul *= m.armPower[side];                 // bras touche : il pend
				bool stepping=leg&&upright&&m.stepFoot>=0&&side==m.stepFoot;
				JointAuthority authority={1.f,1.f};
				if(adaptiveCoordination)
				{
					bool reachingWound=arm&&side>=0&&wound>=0&&side==m.death.grabHand&&g_cfg.grabPull>0.f;
					authority=PoseAuthority(arm,leg,m.protectionBlend,stepping,g_cfg.stepLegRelax,reachingWound,
						upright?(adaptiveArms?(side>=0&&arm?armAuthority[side]:0.f):m.imbalance):0.f);
				}
				else if(stepping) authority.spring=g_cfg.stepLegRelax;
				if(stanceControl&&leg&&side>=0)
				{
					JointAuthority release=StanceLegAuthority(m.stanceVital,LegCapacity(m,side),m.kneeYield[side]);
					authority.spring*=release.spring;authority.damping*=release.damping;
				}
				if(landingActive&&!upright&&!writhing)
				{
					float contact=LandingJointScale(m.landing,LandingBoneRegion(nm));
					authority.spring*=contact;authority.damping*=contact;
				}
				mul*=authority.spring;
				if(fatigueActive) mul*=FatigueAvailability(m.jointFatigue[k]);
				if (flinch && !leg && !arm && !headPart) mul *= 0.15f;         // une balle dans le tronc : le dos se plie
				V3 extra = {0, 0, 0};
				if(adaptiveCoordination) extra=headDrive*HeadShare(k,headIdx,neckIdx);
				else if (k == headIdx)
				{
					V3 fwd = MulV(Mul(RotOf(cp), m.pose[k]), m.headFwd);        // ou la tete regarde dans la pose
					extra = TurnTo(fwd, lookDir, 1.0f) * g_cfg.headLook;        // au plus ~60 degres vers le tireur
				}
				float damping=g_cfg.poseDamping*poseScale*authority.damping*(fatigueActive?FatigueAvailability(m.jointFatigue[k]):1.f);
				if(adaptiveCoordination&&headPart&&m.death.headWound) damping*=0.12f;
				JointMuscle(ck,cp,m.pose[k],extra,g_cfg.poseStrength*mul*poseScale,damping,g_cfg.poseMaxDv,dt);
			}
			else
			{
				float ik = InvInertia(ck), ip = InvInertia(cp);
				if (ik + ip <= 0.f) continue;
				float damp = headPart ? ((m.death.headWound && (upright||adaptiveCoordination)) ? 0.03f : g_cfg.neckDamping) : g_cfg.jointDamping;
				if (elem == kElem_Shock) damp *= 2.f; // muscles contractes par le courant
				damp *= strength;
				if(balanceArmsActive&&IsArmBone(nm))
				{
					int side=SideOf(nm);
					if(side>=0) damp*=1.f-0.25f*Unit(armAuthority[side]);
				}
				if(stanceControl&&IsLegBone(nm))
				{
					int side=SideOf(nm);
					if(side>=0) damp*=StanceLegAuthority(m.stanceVital,LegCapacity(m,side),m.kneeYield[side]).damping;
				}
				if(landingActive&&!upright&&!writhing) damp*=LandingJointScale(m.landing,LandingBoneRegion(nm));
				if(fatigueActive) damp*=FatigueAvailability(m.jointFatigue[k]);
				if (damp > 0.9f) damp = 0.9f;
				damp = 1.f - powf(1.f - damp, dt * 60.f); // reglage donne pour 60 images/s, meme effet a tout framerate
				V3 wrel = Load3(ck, hk::kAngVelocity) - Load3(cp, hk::kAngVelocity);
				ApplyRelativeAngularChange(ck, cp, wrel * -damp);
			}
			touched[k] = touched[p] = true;
		}

		// Guider le plan de flexion des genoux charges, pendant le relachement.
		// La cible de BendTarget respecte la geometrie courante ; aucune
		// extension forcee, aucun nouvel angle limite ni deplacement direct.
		if(stanceControl&&upright&&g_cfg.sag>0.f)
		{
			V3 anterior=Norm(ToWorld(b[chest].rb,m.chestForwardLocal));
			if(Len(anterior)>0.5f)
			{
				for(int side=0;side<2;++side)
				{
					if(!m.balanceGrounded[side]||side==m.stepFoot||m.kneeYield[side]<0.05f) continue;
					int root=FindBody(b,n,side?"Bip01 R Thigh":"Bip01 L Thigh");
					int knee=FindBody(b,n,side?"Bip01 R Calf":"Bip01 L Calf");
					int foot=FindBody(b,n,side?"Bip01 R Foot":"Bip01 L Foot");
					float effort=Unit(m.kneeYield[side]*m.stanceVital*LegCapacity(m,side));
					GuideBend(b,root,knee,foot,anterior,m.legSegments[side],effort,dt,touched);
				}
			}
		}

		// 2. les mains se tendent pour amortir la chute
		const char* sides[2][2] = {{"Bip01 L Hand", "Bip01 L UpperArm"}, {"Bip01 R Hand", "Bip01 R UpperArm"}};
		V3 chestPos = BodyCenter(b[chest].rb);
		bool protecting=adaptiveReflex&&!upright&&!writhing&&!flying;
		if(protecting&&g_cfg.terrainAware&&g_cfg.braceEnvironment)
		{
			if(!m.nextImpactProbe||now>=m.nextImpactProbe)
			{
				m.predictedImpactValid=false;
				if(TakePredictionBudget(g_predictionBudget))
				{
					m.nextImpactProbe=now+100;
					m.predictedImpactValid=PredictImpact(b,n,b[chest].rb,chestPos,
						Load3(b[chest].rb,hk::kLinVelocity),GravityOf(b[chest].rb),m.bodyScale,m.predictedImpact);
				}
				else if(g_cfg.performanceLog) ++g_perf.predictionSkipped;
			}
		}
		else {m.predictedImpactValid=false;m.nextImpactProbe=0;}
		FallFrame frame={}; V3 direction={},headPos=chestPos;
		if(protecting&&Dyn(b,pelvis))
		{
			int ls=FindBody(b,n,sides[0][1]),rs=FindBody(b,n,sides[1][1]),head=FindBody(b,n,"Bip01 Head");
			V3 pel=BodyCenter(b[pelvis].rb);
			if(ls>=0&&rs>=0)
				frame=MakeFallFrame(pel,chestPos,BodyCenter(b[ls].rb),BodyCenter(b[rs].rb),ToWorld(b[chest].rb,m.chestForwardLocal));
			if(head>=0) headPos=BodyCenter(b[head].rb);
			else headPos=chestPos+Norm(chestPos-pel)*(0.28f*m.bodyScale);
			float scale=sqrtf(m.bodyScale*Len(GravityOf(b[chest].rb)));
			V3 lean=(chestPos-pel)*(1.f/fmaxf(0.001f,m.bodyScale));
			direction=FallDirection(observedMass>0.f?observed:Load3(b[chest].rb,hk::kLinVelocity),lean,m.fallDir,scale);
			V3 redirected=Norm(Flat(m.reflex.approach));
			if(Len(redirected)>0.5f&&m.reflex.pulse>0.f)
				direction=Norm(direction*(1.f-m.reflex.pulse)+redirected*m.reflex.pulse);
			if(frame.valid)
			{
				// Pendant la chute, orienter doucement les genoux dans leur plan de flexion,
				// sans forcer une extension ni les soustraire a la gravite.
				for(int s=0;s<2;++s)
				{
					int root=FindBody(b,n,s?"Bip01 R Thigh":"Bip01 L Thigh");
					int knee=FindBody(b,n,s?"Bip01 R Calf":"Bip01 L Calf");
					int foot=FindBody(b,n,s?"Bip01 R Foot":"Bip01 L Foot");
					V3 pole=frame.anterior+frame.right*(s?0.12f:-0.12f);
					float contact=landingActive?LandingJointScale(m.landing,s?LandingRegion::RightLeg:LandingRegion::LeftLeg):1.f;
					GuideBend(b,root,knee,foot,pole,m.legSegments[s],strength*LegCapacity(m,s)*contact,dt,touched);
				}
			}
		}
		else m.guardInitialized[0]=m.guardInitialized[1]=false;
		for (int s = 0; s < 2 && !flying && elem != kElem_Shock; ++s)
		{
			int hand = FindBody(b, n, sides[s][0]);
			int shoulder = FindBody(b, n, sides[s][1]);
			if (hand < 0 || shoulder < 0 || !hk::IsDynamic(At<UInt8>(b[hand].rb, hk::kMotionType))) continue;
			V3 sh = BodyCenter(b[shoulder].rb);
			if(m.armReach[s]>0.f) m.reach=m.armReach[s];
			else m.reach=Len(BodyCenter(b[hand].rb)-sh)*1.25f;
			V3 target;
			float pull = strength;
			if (wound >= 0 && s == m.death.grabHand)
			{
				// 3. la main va sur la plaie, qui suit l'os touche dans sa chute
				target = BodyCenter(b[wound].rb) + ToWorld(b[wound].rb, m.death.woundLocal);
				pull *= g_cfg.grabPull;
			}
			else if (elem == kElem_Fire)
			{
				target = chestPos + m.flail[s] * (m.reach * 0.7f);
				pull *= g_cfg.fireArmPull;
			}
			else if (writhing)
			{
				// au sol : la main erre pres du ventre et de la poitrine
				target = chestPos + m.flail[s] * (m.reach * 0.35f) + V3{0, 0, -m.reach * 0.2f};
				pull *= g_cfg.writhePull*(adaptiveCoordination?m.floorBlend:1.f);
				if(adaptiveGround)
				{
					V3 pel=pelvis>=0?BodyCenter(b[pelvis].rb):chestPos;
					V3 anterior=Norm(ToWorld(b[chest].rb,m.chestForwardLocal));
					target=GroundHandTarget(sh,chestPos,pel,anterior,m.reach,floorDrive[s]);
					pull*=floorDrive[s].effort;
				}
			}
			else if (upright&&adaptiveArms)
			{
				target=BodyCenter(b[hand].rb);
				pull=0.f;
				if(balanceArmsActive)
				{
					V3 desired={};
					float phase=m.stepFoot>=0&&m.stepDur>0.f?Unit(AdaptiveStepElapsed(m.stepStarted,now)/m.stepDur):0.f;
					if(BalanceArmGoal(m.balanceArmSample,sh-chestPos,ToWorld(b[chest].rb,m.chestForwardLocal),
						s,m.stepFoot,m.stepTarget-m.stepStart,phase,m.balanceArmDemand,m.reach,desired))
					{
						V3 local=ToLocal(b[chest].rb,desired);
						if(!m.balanceArmInitialized[s])
						{
							m.balanceArmOffset[s]=ToLocal(b[chest].rb,LimitOffset(target-sh,m.reach));
							m.balanceArmInitialized[s]=true;
						}
						m.balanceArmOffset[s]=SmoothGuard(m.balanceArmOffset[s],local,dt,m.balanceArmDemand);
						target=sh+ToWorld(b[chest].rb,m.balanceArmOffset[s]);
						pull=strength*g_cfg.balanceArms*vital*(0.25f+1.15f*m.balanceArmDemand);
					}
					else m.balanceArmInitialized[s]=false;
				}
			}
			else if (upright)
			{
				// agonie debout : le bras s'ecarte pour l'equilibre. Plus il part (imbalance), plus les bras vont a
				// l'oppose de sa chute et moulinent, l'un en opposition de l'autre (le « teeter » d'Euphoria)
				V3 side = sh - chestPos;
				side.z = 0.f;
				side = Norm(side);
				float imb = m.imbalance;
				float ph=age*9.f+s*3.14159f+(m.dying&&g_cfg.adaptiveDeaths?m.death.motion.phase:0.f);
				target = sh + side * (m.reach * 0.6f)
					+ m.errDir * (m.reach * imb * (0.3f * cosf(ph) - 0.45f))
					+ V3{0, 0, m.reach * (0.05f + 0.1f * sinf(age * 5.3f + s * 1.7f) + 0.35f * imb * sinf(ph))};
				pull *= g_cfg.balanceArms * (0.6f + 0.8f * imb);
			}
			else
			{
				V3 side = sh - chestPos;
				side.z = 0.f;
				target=m.dying&&g_cfg.adaptiveDeaths?ProtectiveTarget(sh,chestPos,m.fallDir,Load3(b[chest].rb,hk::kLinVelocity),m.reach)
					:sh+m.fallDir*(m.reach*0.6f)+side*0.3f+V3{0,0,-m.reach*0.5f};
			}
			if(protecting&&frame.valid&&m.reach>0.f)
			{
				V3 guard=DirectionalGuard(sh,headPos,frame,direction,s,m.reach,m.reflex.pulse);
				if(landingActive)
				{
					float tuck=0.45f*Unit(m.landing.roll);
					if(m.landing.region==LandingRegion::Head) tuck=fmaxf(tuck,0.65f*Unit(m.landing.pulse));
					V3 close=headPos-sh+frame.right*((s?1.f:-1.f)*0.20f*m.reach);
					close.z=fmaxf(close.z,-0.12f*m.reach);
					guard=guard*(1.f-tuck)+(sh+LimitOffset(close,0.75f*m.reach))*tuck;
				}
				bool guardingWound=wound>=0&&s==m.death.grabHand;
				float risk=Unit(Len(observedMass>0.f?observed:Load3(b[chest].rb,hk::kLinVelocity))/
					fmaxf(0.001f,sqrtf(m.bodyScale*Len(GravityOf(b[chest].rb))))+m.reflex.pulse);
				// Le reflexe de protection peut prendre temporairement le dessus sur la main a la plaie.
				float mix=guardingWound?Unit((risk-0.25f)*1.5f):1.f;
				target=target*(1.f-mix)+guard*mix;
				pull=guardingWound?pull*(1.f-mix)+strength*mix:pull;
				V3 desired=LimitOffset(target-sh,m.reach);
				if(!m.guardInitialized[s]) {m.guardOffset[s]=LimitOffset(BodyCenter(b[hand].rb)-sh,m.reach);m.guardInitialized[s]=true;}
				m.guardOffset[s]=SmoothGuard(m.guardOffset[s],desired,dt,m.reflex.pulse);
				target=sh+m.guardOffset[s];
				int elbow=FindBody(b,n,s?"Bip01 R Forearm":"Bip01 L Forearm");
				V3 pole=frame.right*(s?0.7f:-0.7f)-frame.anterior*0.25f+V3{0,0,-0.5f};
				float contact=landingActive?LandingJointScale(m.landing,s?LandingRegion::RightArm:LandingRegion::LeftArm):1.f;
				GuideBend(b,shoulder,elbow,hand,pole,m.armSegments[s],strength*ArmCapacity(m,s)*mix*m.protectionBlend*contact,dt,touched);
			}
			if (g_cfg.terrainAware && g_cfg.braceEnvironment && !writhing && elem == kElem_None
				&& !(wound >= 0 && s == m.death.grabHand) && (!upright || m.imbalance > 0.3f))
			{
				if (now >= m.braceCheck[s])
				{
					m.braceCheck[s] = now + 100;
					V3 rayDirection = Norm(target - sh);
					V3 predicted=m.predictedImpact-sh;float distance=Len(predicted);
					// Le rayon de la main doit toujours retrouver une surface atteignable.
					// L'estimation du torse n'est jamais un objet a saisir.
					if(m.predictedImpactValid&&std::isfinite(distance)&&distance>=0.15f*m.reach&&distance<=1.05f*m.reach)
						rayDirection=Norm(predicted);
					V3 hit;
					m.braceObject[s]=nullptr;
					m.braceValid[s] = RaycastEnvironment(b,n,b[hand].rb,sh,sh+rayDirection*m.reach,hit,&m.braceObject[s])
						&& BraceTarget(sh,hit,m.reach,m.braceTarget[s]);
				}
				if (g_cfg.gripEnvironment && UpdateGrip(m,b,n,hand,s,sh,dt,now)) continue;
				if (m.braceValid[s] && Len(m.braceTarget[s]-sh) <= m.reach)
				{
					target = m.braceTarget[s];
					pull *= 1.15f;
				}
			}
			if(m.grip[s].other && (!g_cfg.gripEnvironment || !g_cfg.braceEnvironment || !g_cfg.terrainAware || writhing || elem!=kElem_None || (upright && m.imbalance<=0.3f))) ReleaseGrip(m.grip[s],now);
			if(adaptiveGround)
			{
				if(wound>=0&&s==m.death.grabHand) pull*=m.floorBlend*(0.25f+0.75f*floorDrive[s].effort);
				V3 desired=LimitOffset(target-sh,m.reach);
				if(!m.floorTargetInitialized[s])
				{
					m.floorTargetInitialized[s]=true;m.floorOffset[s]=LimitOffset(BodyCenter(b[hand].rb)-sh,m.reach);
				}
				m.floorOffset[s]=SmoothGuard(m.floorOffset[s],desired,dt,0.f);
				target=sh+m.floorOffset[s];
			}
			V3 reachVec=target-sh; float targetDist=Len(reachVec);
			if(!Finite(target)||!std::isfinite(targetDist)||!(m.reach>0.f)) continue;
			if(targetDist>m.reach) target=sh+reachVec*(m.reach/targetDist);
			if(landingActive&&!upright&&!writhing) pull*=LandingJointScale(m.landing,s?LandingRegion::RightArm:LandingRegion::LeftArm);
			if(fatigueActive) PullAdaptiveLimb(b,hand,chest,target,pull*ArmCapacity(m,s),dt,m.reach);
			else PullHand(b,hand,chest,target,pull*m.armPower[s],dt);
			touched[hand] = touched[chest] = true;
		}

		if(internal.valid)
		{
			bool support[kMaxBodies]={};
			if(upright&&legs)
			{
				const char* feet[2]={"Bip01 L Foot","Bip01 R Foot"};
				const char* calves[2]={"Bip01 L Calf","Bip01 R Calf"};
				// Reutiliser l'appui AVANT nos impulsions : un pied pousse vers le sol
				// ne doit pas etre reclassifie comme en vol par notre propre controleur.
				for(int s=0;s<2;++s)
				{
					if(!m.balanceGrounded[s]||s==m.stepFoot) continue;
					int foot=FindBody(b,n,feet[s]),calf=FindBody(b,n,calves[s]);
					if(Dyn(b,foot)&&Dyn(b,calf)) support[foot]=support[calf]=true;
				}
			}
			else if(upright&&!humanoid) memcpy(support,creatureSupports,sizeof(support));
			float g=Len(GravityOf(b[chest].rb));
			float h=fmaxf(0.01f,m.bodyScale);
			ReachPair pairs[4];int count=humanoid?BuildReachPairs(m,b,n,skeletonSignature,pairs):0;
			internal.Project(b,support,fmaxf(10.f*g*dt,0.65f*sqrtf(h*g)*dt*60.f),6.f*dt*60.f,touched,pairs,count,dt);
		}
		for (int k = 0; k < n; ++k)
			if (touched[k]) Wake(b[k].rb);
		if(adaptiveFloor) m.floor.RememberVelocity(Load3(b[chest].rb,hk::kLinVelocity).z);
		if(landingActive&&landingMotion.valid&&landingH>0.f&&landingG>0.f&&landingGravity.z<-0.5f*landingG)
		{
			V3 v;float mass;
			if(CenterVelocity(b,n,v,mass)) RememberLanding(m.landing,b,n,skeletonSignature,v);
			else m.landing={};
		}
		if(upright&&!humanoid&&g_cfg.adaptiveDeaths&&!(g_cfg.creatureSupport&&g_cfg.terrainAware)) RememberCreatureVelocities(m,b,n);
		// Comparer au prochain pas la vitesse apres nos propres impulsions, pas avant.
		if(adaptiveReflex&&m.reflex.sampled)
		{
			V3 finalV; float finalMass;
			if(CenterVelocity(b,n,finalV,finalMass)) {m.reflex.previous=finalV;m.reflex.mass=finalMass;}
			else m.reflex=FallReflex{};
		}
		return true;
	}

	// Isoler un acteur fautif au lieu de terminer toutes les reactions en cours.
	bool SafeUpdateMuscle(MuscleTask& m,DWORD now)
	{
		__try { return UpdateMuscle(m,now); }
		__except(EXCEPTION_EXECUTE_HANDLER)
		{
			Log("ERREUR : muscles de %08X, exception %08X (acteur libere)",m.refID,GetExceptionCode());
			return false;
		}
	}

	void UpdateMuscles()
	{
		DWORD now=ReactionNow();
		LARGE_INTEGER begin={},end={},freq={};
		bool profile=g_cfg.performanceLog&&QueryPerformanceFrequency(&freq)&&QueryPerformanceCounter(&begin);
		if(profile&&!g_perf.started) g_perf.started=GetTickCount();
		unsigned actors=0;
		for(const MuscleTask& m:g_muscles) if(m.refID) ++actors;
		g_predictionBudget=PredictionBudget(actors);
		static unsigned first=0;
		for(unsigned i=0;i<kMaxMuscles;++i)
		{
			MuscleTask& m=g_muscles[(first+i)%kMaxMuscles];
			if(!m.refID) continue;
			if(!SafeUpdateMuscle(m,now))
			{
				if(g_cfg.verbose) Log("Muscles de %08X : fin apres %lu ms",m.refID,now-m.start);
				m.refID=0;
			}
		}
		first=(first+1)%kMaxMuscles;
		if(profile&&QueryPerformanceCounter(&end))
		{
			double ms=1000.0*double(end.QuadPart-begin.QuadPart)/double(freq.QuadPart);
			g_perf.ms+=ms; ++g_perf.frames; g_perf.updates+=actors;
			if(ms>g_perf.peak) g_perf.peak=ms;
			if(actors>g_perf.maxActors) g_perf.maxActors=actors;
			if(GetTickCount()-g_perf.started>=5000)
			{
				Log("PERF muscles : moyenne %.3f ms/image, pic %.3f ms, %u acteurs max, %u mises a jour, %u rayons",
					g_perf.ms/g_perf.frames,g_perf.peak,g_perf.maxActors,g_perf.updates,g_perf.rays);
				Log("PERF horloge : PSI avance %u, attente %u, recalage %u, temps cumule acteurs %.3f s, delta max %.4f s, images longues ignorees %u, predictions differees %u",
					g_perf.psiAdvance,g_perf.psiWait,g_perf.psiReset,g_perf.psiSeconds,g_perf.psiMax,g_perf.gapSkips,g_perf.predictionSkipped);
				g_perf=PerfCounters{};
			}
		}
		else if(!g_cfg.performanceLog) g_perf=PerfCounters{};
	}

	// ------------------------------------------------------------------ coup fatal : poussee differee
	// Au moment du coup fatal, le PNJ est souvent encore anime : le moteur ignorerait la poussee. On la garde, et
	// on l'applique des que ses corps deviennent dynamiques (ragdoll de mort), au meme os et au meme point de l'os.
	// Meme mecanisme pour un PNJ renverse (PushActorAway) : son ragdoll ne commence qu'une image ou deux plus tard.
	struct PendingPush
	{
		UInt32 refID;      // 0 = case libre
		void* ref;         // compare a la table des formes avant chaque usage
		char bone[32];
		V3 J;              // impulsion, unites Havok
		V3 offset;         // point d'impact dans le repere LOCAL de l'os au moment du coup
		V3 carry;          // vitesse de course a ajouter a tous les corps (unites Havok/s)
		const char* what;  // "Mort" ou "Chute", pour le journal
		DWORD start;       // ReactionNow
		DeathStyle death;  // facon de mourir (Mort seulement)
		bool activationAttempted;
		bool hasSnapshot;
		bool noImpact;
		bool confirmedFatal;
		UInt32 feedbackSerial;
		MuscleTask snapshot; // valeurs de pose seulement, jamais de pointeurs d'os
	};
	constexpr int kMaxPending = 16;
	PendingPush g_pending[kMaxPending] = {};

	void ClearPending() { memset(g_pending, 0, sizeof(g_pending)); }

	// Ajoute la meme vitesse a tous les corps dynamiques : l'elan que l'acteur avait avant de tomber.
	int AddVelocityToAll(const Body* b, int n, V3 v)
	{
		if (!Finite(v)||Len(v)<1e-3f) return 0;
		int done = 0;
		for (int k = 0; k < n; ++k)
		{
			if (!hk::IsDynamic(At<UInt8>(b[k].rb, hk::kMotionType))) continue;
			if(!Finite(Load3(b[k].rb,hk::kLinVelocity)+v)) continue;
			AddLinVel(b[k].rb,v);
			Wake(b[k].rb);
			++done;
		}
		return done;
	}

	// Le jeu peut deja avoir transfere l'elan de course. Completer uniquement la composante manquante.
	V3 MissingCarry(V3 desired,V3 current)
	{
		if(!Finite(desired)||!Finite(current)) return {0,0,0};
		float speed=Len(desired);
		if(!(speed>1e-3f)) return {0,0,0};
		V3 dir=desired*(1.f/speed);
		return dir*fminf(speed,fmaxf(0.f,speed-Dot(current,dir)));
	}
	int PreserveCarry(const Body* b,int n,V3 desired)
	{
		float mass=0.f; V3 sum={};
		for(int k=0;k<n;++k) if(Dyn(b,k))
		{
			float mk=MassOf(b[k].rb); mass+=mk; sum=sum+Load3(b[k].rb,hk::kLinVelocity)*mk;
		}
		if(!(mass>0.f)||!Finite(sum)) return 0;
		return AddVelocityToAll(b,n,MissingCarry(desired,sum*(1.f/mass)));
	}
	bool DeathPhysicsReady(const Body* b,int n,bool confirmedDead)
	{
		return confirmedDead&&n>0&&Dyn(b,ChestOf(b,n));
	}
	// Un candidat issu d'un coup non fatal ne vaut pas confirmation de la cause de mort.
	bool FreshDeathCandidate(bool confirmed,DWORD elapsed) {return confirmed||elapsed<=200;}
	int PendingPriority(const char* what,bool confirmed)
	{
		return what&&!strcmp(what,"Mort")?(confirmed?3:1):2;
	}
	PendingPush* SelectPendingSlot(PendingPush* list,int count,UInt32 id,void* target,const char* what,bool confirmed,bool noImpact,DWORD now)
	{
		PendingPush *empty=nullptr,*victim=nullptr;
		int priority=PendingPriority(what,confirmed||noImpact),lowest=4;
		for(int k=0;k<count;++k)
		{
			PendingPush& p=list[k];
			if(!p.refID) {if(!empty) empty=&p;continue;}
			if(p.refID==id&&p.ref==target&&p.what&&!strcmp(p.what,what))
			{
				// Un candidat non fatal ne remplace jamais une mort deja confirmee.
				// Une mort sans impact peut etre precisee par OnHit dans sa fenetre initiale.
				if(p.confirmedFatal&&!p.noImpact&&(!confirmed||noImpact)) return nullptr;
				if(p.noImpact&&!confirmed&&!noImpact&&now-p.start>120) return nullptr;
				return &p;
			}
			int rank=PendingPriority(p.what,p.confirmedFatal);
			if(rank<=priority&&(rank<lowest||(rank==lowest&&victim&&now-p.start>now-victim->start)))
			{victim=&p;lowest=rank;}
		}
		// Pas d'eviction d'une mort confirmee par un evenement de meme priorite.
		return empty?empty:(lowest==3?nullptr:victim);
	}
	void QueuePush(void* target, const char* what, const char* bone, V3 J, V3 offset, V3 carry, const DeathStyle* death,const MuscleTask* snapshot=nullptr,bool noImpact=false,bool confirmedFatal=false)
	{
		DWORD now=ReactionNow();
		PendingPush* slot=SelectPendingSlot(g_pending,kMaxPending,RefID(target),target,what,confirmedFatal,noImpact,now);
		if(!slot) return;
		bool inheritConfirmation=slot->refID==RefID(target)&&slot->ref==target&&slot->what&&!strcmp(slot->what,what)&&
			slot->noImpact&&slot->confirmedFatal&&now-slot->start<=120;
		slot->refID = RefID(target);
		slot->ref = target;
		snprintf(slot->bone, sizeof(slot->bone), "%s", bone ? bone : "Bip01 Spine2");
		slot->J = J;
		slot->offset = offset;
		slot->carry = carry;
		slot->what = what;
		slot->start = ReactionNow();
		slot->death = death ? *death : DeathStyle{};
		slot->activationAttempted=false;
		slot->hasSnapshot=snapshot!=nullptr;
		slot->noImpact=noImpact;
		slot->confirmedFatal=confirmedFatal||noImpact||inheritConfirmation;
		slot->feedbackSerial=0;
		if(!strcmp(what,"Feedback"))
			for(const MuscleTask& task:g_muscles) if(task.refID==slot->refID&&task.ref==target&&task.nativeTask) {slot->feedbackSerial=task.taskSerial;break;}
		if(snapshot) slot->snapshot=*snapshot;
	}

	// Un seul transfert de l'elan de mort, meme si OnHit et une poussee differee se croisent.
	bool DeathImpulseApplied(void* ref);
	void MarkDeathImpulse(void* ref);
	void CancelPendingDeath(void* ref)
	{
		for(PendingPush& p:g_pending) if(p.refID&&p.ref==ref&&p.what&&!strcmp(p.what,"Mort")) p.refID=0;
	}

	bool MatchesFeedbackTask(const PendingPush& p,const MuscleTask& task,DWORD now)
	{
		return p.feedbackSerial&&task.refID==p.refID&&task.ref==p.ref&&task.nativeTask&&
			task.taskSerial==p.feedbackSerial&&now-task.start<=250;
	}
	void ProcessPending()
	{
		DWORD now = ReactionNow();
		for (PendingPush& p : g_pending)
		{
			if (!p.refID) continue;
			DWORD waited = now - p.start;
			if (forms::LookupByID(p.refID) != p.ref) { p.refID = 0; continue; } // decharge entre-temps
			bool death = !strcmp(p.what, "Mort");
			if(death&&DeathImpulseApplied(p.ref)) { p.refID=0; continue; }
			bool feedback = !strcmp(p.what,"Feedback");
			if (!death && !g_cfg.livingReactions) { p.refID=0; continue; }
			if (feedback && (!g_cfg.nativeFeedback || waited>250 || KnockedState(p.ref)!=0)) { p.refID=0; continue; }
			bool dead=IsDead(p.ref);
			if(death&&dead&&!p.noImpact&&!p.confirmedFatal&&g_cfg.adaptiveDeaths)
			{
				if(!FreshDeathCandidate(false,waited))
				{
					// Ne pas attribuer une ancienne poussee a une mort sans lien confirme.
					p.noImpact=true;p.J=p.carry=p.offset=V3{0,0,0};p.hasSnapshot=false;
					p.death=DeathStyle{};p.death.motion=ChooseDeathMotion(HitRegion::Torso,0.5f,0.5f);
					p.death.writhe=g_cfg.writhe&&Chance(g_cfg.writheChance);
					if(g_cfg.verbose) Log("Mort de %08X : ancien impact ignore (%lu ms)",p.refID,waited);
				}
				p.confirmedFatal=true;
			}
			if(death&&p.noImpact&&waited<120) continue; // laisser OnHit fournir le profil exact
			if (!death && dead) { p.refID = 0; continue; }
			if(feedback)
			{
				bool active=false;
				for(const MuscleTask& task:g_muscles) if(MatchesFeedbackTask(p,task,now)) {active=true;break;}
				if(!active) {p.refID=0;continue;}
			}
			if(feedback&&!p.activationAttempted)
			{
				p.activationAttempted=true;
				if(!ActivateNativeFeedback(p.ref))
				{
					for(MuscleTask& task:g_muscles) if(MatchesFeedbackTask(p,task,now)) task.refID=0;
					p.refID=0; continue;
				}
				if(g_cfg.verbose) Log("Feedback natif %08X : actif",p.refID);
			}
			if(feedback && !NativeFeedbackAvailable(p.ref,true)) { p.refID=0; continue; }
			if(!death && !feedback)
			{
				SInt32 knocked=KnockedState(p.ref);
				if(knocked!=1 && knocked!=2)
				{
					if(knocked!=0 || waited>DWORD(g_cfg.fatalWait*1000.f)) p.refID=0;
					continue;
				}
			}
			if (death && !dead)
			{
				// toujours vivant : ce coup n'etait pas le dernier ; rien a faire (les vivants restent ceux du jeu)
				if (waited > (DWORD)(g_cfg.fatalWait * 1000.f)) p.refID = 0;
				continue;
			}
			Body b[kMaxBodies];
			int n = CollectBodies(p.ref, b);
			int i=n?FindBody(b,n,p.bone):-1;
			bool ready=!death||DeathPhysicsReady(b,n,dead);
			// Si le squelette de mort remplace l'os touche, reprendre le torse apres une courte attente.
			bool fallback=death&&ready&&waited>=120&&(i<0||!Dyn(b,i));
			if(fallback) i=ChestOf(b,n);
			if(ready&&Dyn(b,i))
			{
				int carried=p.noImpact?0:PreserveCarry(b,n,p.carry);
				int pushed=p.noImpact?0:PushBodyAndNeighbours(b,n,i,p.J,BodyCenter(b[i].rb)+(fallback?V3{0,0,0}:ToWorld(b[i].rb,p.offset)));
				if(death&&(pushed||p.noImpact)) MarkDeathImpulse(p.ref);
				if(!feedback) StartMuscles(p.ref,death,p.carry+Norm(p.J),&p.death,false,false,p.hasSnapshot?&p.snapshot:nullptr);
				if (g_cfg.verbose)
					Log("%s de %08X : poussee %.1f sur %s appliquee apres %lu ms, %d corps pousses, elan %.2f sur %d corps",
						p.what, p.refID, Len(p.J), p.bone, waited, pushed, Len(p.carry), carried);
				p.refID = 0;
			}
			else if (waited > (DWORD)(g_cfg.fatalWait * 1000.f))
			{
				if (g_cfg.verbose)
					Log("%s de %08X : toujours anime apres %lu ms, poussee abandonnee", p.what, p.refID, waited);
				p.refID = 0;
			}
		}
	}

	// ------------------------------------------------------------------ etat des acteurs : charge des coups
	// Chaque coup ajoute sa force a la « charge » du PNJ ; la charge perd la moitie de sa valeur toutes les
	// fChargeHalfLife secondes. Une rafale ou plusieurs balles rapprochees font donc tituber puis tomber.
	struct ActorState
	{
		UInt32 refID;
		float charge;
		DWORD lastHit;
		DWORD lastStagger;
		DWORD burnUntil;   // etape 6 : en feu jusqu'a (ReactionNow)
		DWORD shockUntil;  // electrocute jusqu'a
		DWORD nextFlail;
		DWORD deathTick;   // premiere fois qu'on l'a vu mort : un coup bien apres = tir sur un cadavre
		void* ref;
		bool deathImpulseApplied;
		float shockPhase;
	};
	constexpr int kMaxStates = 64;
	ActorState g_states[kMaxStates] = {};

	ActorState& StateOf(void* ref)
	{
		UInt32 id = RefID(ref);
		ActorState* oldest = &g_states[0];
		for (ActorState& s : g_states)
		{
			if (s.refID == id && s.ref == ref) return s;
			if (s.refID == id) s = ActorState{};
			if (!s.refID) oldest = &s;
			else if (oldest->refID && s.lastHit < oldest->lastHit) oldest = &s;
		}
		*oldest = {id, 0.f, ReactionNow(), 0, 0, 0, 0, 0, ref};
		return *oldest;
	}

	bool DeathImpulseApplied(void* ref)
	{
		for(ActorState& s:g_states) if(s.ref==ref&&s.refID==RefID(ref)) return s.deathImpulseApplied;
		return false;
	}
	void MarkDeathImpulse(void* ref) { StateOf(ref).deathImpulseApplied=true; }

	float AddCharge(ActorState& s, float amount)
	{
		DWORD now = ReactionNow();
		float dt = (now - s.lastHit) / 1000.f;
		if (g_cfg.stressHalfLife > 0.f) s.charge *= powf(0.5f, dt / g_cfg.stressHalfLife);
		s.charge += amount;
		s.lastHit = now;
		return s.charge;
	}

	// ------------------------------------------------------------------ titube et tombe (fonctions du jeu)
	void* ProcessOf(void* actorRef) { return At<void*>(actorRef, actor::kProcess); }

	bool IsHighProcess(void* actorRef)
	{
		void* p = ProcessOf(actorRef);
		return p && At<UInt32>(p, actor::kProcess_Level) == 0;
	}

	SInt32 KnockedState(void* actorRef)
	{
		void* p = ProcessOf(actorRef);
		if (!p || At<UInt32>(p, actor::kProcess_Level) > 1) return -1;
		return At<signed char>(p, actor::kProcess_Knocked);
	}

	// Vitesse de deplacement de l'acteur (controleur de personnage), unites Havok/s
	V3 MoveVelocity(void* actorRef)
	{
		void* p = ProcessOf(actorRef);
		if (!p || At<UInt32>(p, actor::kProcess_Level) > 1) return {0, 0, 0};
		void* cc = At<void*>(p, actor::kProcess_CharCtrl);
		return cc ? Load3(cc, actor::kCharCtrl_Velocity) : V3{0, 0, 0};
	}

	UInt32 g_staggerGroup = 0xFFFFFFFF; // cherche par son nom au demarrage

	void FindAnimGroups()
	{
		for (UInt32 i = 0; i < anim::kGroupCount; ++i)
		{
			const char* name = At<const char*>((void*)anim::kAddr_GroupInfos, i * anim::kGroupInfoSize);
			if (name && !_stricmp(name, "Stagger")) g_staggerGroup = i;
		}
		if (g_staggerGroup != 0xFFFFFFFF) Log("Groupe d'animation Stagger : %02X", g_staggerGroup);
		else Log("ERREUR : groupe d'animation Stagger introuvable, titubement desactive");
	}

	// Joue le groupe d'animation sur l'acteur (meme suite d'appels que la commande PlayGroup)
	bool PlayAnimGroup(void* actorRef, UInt32 group)
	{
		using GetAnimData = void* (__thiscall*)(void*);
		void* ad = ((GetAnimData)(*(void***)actorRef)[actor::kVtbl_GetAnimData / 4])(actorRef);
		if (!ad) return false;
		UInt32 full = ((UInt32(__thiscall*)(void*, UInt32, UInt32, UInt32, void*))anim::kAddr_ResolveGroup)(actorRef, group, 0, 0, ad);
		((void(__thiscall*)(void*, UInt32, UInt32, SInt32, SInt32))anim::kAddr_PlayGroup)(ad, full & 0xFFFF, 1, -1, -1);
		((void(__thiscall*)(void*, UInt32, UInt32))anim::kAddr_ActorAnimNotify)(actorRef, 0xE, At<UInt32>(ad, anim::kAnimData_E4));
		((void(__thiscall*)(void*, UInt32))anim::kAddr_ActorAnimDone)(actorRef, 1);
		return true;
	}

	// Renverse l'acteur loin du point src (unites du jeu), comme la commande PushActorAway
	void KnockDown(void* actorRef, V3 src, float force)
	{
		void* p = ProcessOf(actorRef);
		using Fn = void(__thiscall*)(void*, void*, float, float, float, float);
		((Fn)(*(void***)p)[actor::kProcess_PushActorAway / 4])(p, actorRef, src.x, src.y, src.z, force);
	}

	// ------------------------------------------------------------------ reaction a un coup
	// Etape 7 : decrit une fois le squelette de chaque type de creature (forme de base) : nombre de corps, masse,
	// torse retenu, et les noms des os physiques.
	void LogCreatureSkeleton(void* ref, const Body* b, int n, float mass)
	{
		static UInt32 seen[64] = {};
		static int count = 0;
		UInt32 base = RefID(At<void*>(ref, refr::kBaseForm));
		for (int k = 0; k < count; ++k)
			if (seen[k] == base) return;
		if (count < 64) seen[count++] = base;
		char names[512];
		int len = 0;
		names[0] = 0;
		for (int k = 0; k < n && len < (int)sizeof(names) - 40; ++k)
			len += snprintf(names + len, sizeof(names) - len, "%s%s", k ? ", " : "", b[k].name ? b[k].name : "?");
		int chest = ChestOf(b, n);
		Log("Creature %08X : %d corps, masse %.1f (humain %.1f), torse %s, %s : %s", base, n, mass, g_humanMass,
			chest >= 0 && b[chest].name ? b[chest].name : "?", IsHumanoid(b, n) ? "humanoide" : "non humanoide", names);
	}

	// Element du coup : par la resistance de l'arme (feu, electricite, IEM), sinon par le type du projectile (flamme)
	int ElementOf(void* weapon, void* proj, void* attacker, bool explosion)
	{
		if (weapon && At<UInt8>(weapon, form::kTypeID) == 0x28)
		{
			SInt32 r = At<SInt32>(weapon, weap::kResistType);
			if (r == av::kFireResist) return kElem_Fire;
			if (r == av::kElectricResist || r == av::kEmpResist) return kElem_Shock;
		}
		if (proj && proj != attacker && !explosion)
		{
			void* base = At<void*>(proj, refr::kBaseForm);
			if (base && At<UInt8>(base, form::kTypeID) == 0x33 && At<UInt16>(base, projform::kType) == projform::kType_Flame)
				return kElem_Fire;
		}
		return kElem_None;
	}

	void React(void* target, void* attacker)
	{
		void* hd = HitDataOf(target);
		if (!hd) { if (g_cfg.verbose) Log("Coup sur %08X : pas de donnees de coup", RefID(target)); return; }

		Body b[kMaxBodies];
		int n = CollectBodies(target, b);
		if (!n) return;

		bool creature = At<UInt8>(target, form::kTypeID) == form::kType_Creature;
		float mass = TotalMass(b, n);

		// etape 8 : le squelette humain doit porter ses corps physiques (NV Compatibility Skeleton en a 18).
		// Sa masse sert de reference pour les creatures (etape 7).
		static bool skeletonChecked = false;
		if (!skeletonChecked && !creature)
		{
			skeletonChecked = true;
			if (n < 15 || FindBody(b, n, "Bip01 Spine2") < 0)
				Log("ATTENTION : le premier PNJ touche n'a que %d corps physiques (18 attendus avec NV Compatibility Skeleton). "
					"Un autre squelette l'ecrase peut-etre : charge NV Compatibility Skeleton en dernier.", n);
			else
			{
				g_humanMass = mass;
				Log("Squelette humain : %d corps physiques, masse %.1f, ok", n, mass);
			}
		}

		// etape 7 : chaque type de creature est decrit une fois dans le journal (utile pour regler)
		if (creature) LogCreatureSkeleton(target, b, n, mass);

		// taille : les seuils de titubement et de chute suivent la masse (un deathclaw ne tombe pas comme un rat-taupe)
		float size = 1.f;
		if (g_cfg.massScaling && g_humanMass > 0.f && mass > 0.f)
		{
			size = sqrtf(mass / g_humanMass);
			if (size < 0.5f) size = 0.5f;
			if (size > 3.f) size = 3.f;
		}
		float thresholdMult = size * (creature ? g_cfg.creatureThreshold : 1.f);

		UInt32 flags = At<UInt32>(hd, hit::kFlags);
		float dmg = At<float>(hd, hit::kHealthDmg);
		if(!std::isfinite(dmg)) return;
		dmg=fmaxf(0.f,dmg);
		void* proj = At<void*>(hd, hit::kProjectile);
		bool explosion = (flags & hit::kFlag_IsExplosionHit) != 0;
		bool melee = !explosion && (!proj || proj == attacker);
		void* weapon = At<void*>(hd, hit::kWeapon);
		int elem = g_cfg.elements ? ElementOf(weapon, proj, attacker, explosion) : kElem_None;
		V3 impact = Load3(hd, hit::kImpactPos);
		bool hasImpact=Finite(impact)&&Len(impact)>1.f;

		// corps touche : le plus proche du point d'impact, sinon le torse
		int i = hasImpact ? NearestBody(b, n, impact * hk::kGameToHavok) : -1;
		if (i < 0) i = ChestOf(b, n);
		if (i < 0) i = 0;
		V3 p = hasImpact ? impact * hk::kGameToHavok : BodyCenter(b[i].rb);

		// direction : de la source (tireur, ou centre de l'explosion) vers le point touche, a plat, plus un peu de hauteur
		void* from = explosion && proj ? proj : attacker;
		V3 src = from ? Load3(from, refr::kPos) * hk::kGameToHavok : p - V3{0, 1, 0};
		V3 dir = p - src;
		dir.z = 0.f;
		dir = Norm(dir);
		dir.z = explosion ? g_cfg.explosionUp : g_cfg.up; // une explosion souleve
		dir = Norm(dir);

		// force du coup ; un fusil a pompe compte tous ses plombs (xNVSE ne signale qu'un coup par image)
		int pellets = (!explosion && weapon) ? At<UInt8>(weapon, weap::kNumProjectiles) : 1;
		if (pellets < 1) pellets = 1;
		float force = (g_cfg.basePush + dmg * g_cfg.pushPerDamage) * pellets;
		if (melee) force *= g_cfg.meleeMult;
		if (explosion) force *= g_cfg.explosionMult;
		if (flags & hit::kFlag_IsCritical) force *= g_cfg.criticalMult;
		float push = force > g_cfg.maxPush ? g_cfg.maxPush : force; // impulsion physique, plafonnee

		// Coup fatal : le drapeau du jeu, ou l'acteur deja mourant. Sinon on ne le sait pas encore : la poussee de mort
		// est gardee en attente et ne servira que s'il est mort quand son ragdoll demarre.
		bool fatal = (flags & hit::kFlag_IsFatal) != 0 || IsDead(target);
		bool living = g_cfg.livingReactions; // 0 par defaut : les vivants restent ceux du jeu de base
		float deathPush = push * g_cfg.fatalMult;

		// classement des vivants : tressaille, titube, ou tombe selon la charge accumulee (si living)
		ActorState& st = StateOf(target);
		float charge = living ? AddCharge(st, force) : 0.f;
		if (!living) st.lastHit = ReactionNow(); // garde la case de ce PNJ (les plus anciennes sont reprises)
		// cadavre : deja mort depuis plus d'une seconde ; il est seulement pousse, sans nouvelle facon de mourir
		// en agonie : la balle le pousse (il titube de lui-meme) et lui retire des forces
		bool corpse = false, agony = false;
		if (IsDead(target))
		{
			if (!st.deathTick) st.deathTick = ReactionNow();
			agony=AgonyHit(target,b,n,i,p,Unit(dmg*pellets/fmaxf(1.f,g_cfg.balanceMaxDamage)));
			corpse = agony || st.deathImpulseApplied || ReactionNow() - st.deathTick > 1000;
		}
		else if(!fatal) { st.deathTick=0; st.deathImpulseApplied=false; }
		SInt32 knocked = KnockedState(target);
		bool standing = living && knocked == 0 && IsHighProcess(target) && target != Player();
		// Explosion Reactions joue deja ses animations sur un vivant touche par une explosion : on lui laisse la place
		if (explosion && g_explosionReactions && g_cfg.yieldExplosionReactions) standing = false;
		const char* reaction = living ? "tressaille" : "vivant : jeu de base";
		V3 movement=MoveVelocity(target);
		V3 carry=movement*g_cfg.carryVelocity;
		V3 deathCarry = carry;
		float staggerAt = g_cfg.staggerAt * thresholdMult;
		float knockAt = g_cfg.knockAt * thresholdMult;
		bool canStagger = g_cfg.stagger && (!creature || g_cfg.creatureStagger);
		bool canKnock = g_cfg.knockdown && (!creature || g_cfg.creatureKnockdown);

		// etape 6 : en feu ou electrocute pour un moment ; le premier coup de feu ou de courant fait tituber
		DWORD now = ReactionNow();
		bool elemStagger = false;
		if (elem && !fatal && living)
		{
			DWORD& until = elem == kElem_Fire ? st.burnUntil : st.shockUntil;
			float time = elem == kElem_Fire ? g_cfg.burnTime : g_cfg.shockTime;
			elemStagger=until<=now;
			if(elem==kElem_Shock&&elemStagger) st.shockPhase=0.f;
			until=now+(DWORD)(time*1000.f);
		}

		// etape 5 : facon de mourir (etape 6 : et chute) ; le feu et le courant remplacent main sur la plaie et debout
		// Facon de mourir, choisie a chaque coup (on ne sait pas toujours lequel sera fatal) : elle ne sert que si le PNJ
		// meurt. Facon Euphoria, exageree : presque chaque mort (tir a la tete compris) commence par une agonie debout :
		// il cherche son equilibre, fait des pas, encaisse les balles, puis ses jambes cedent et il se tord au sol.
		// Seules les explosions, le feu, le courant et les degats enormes (fMaxDamage) le jettent directement.
		DeathStyle ds = {};
		ds.element = elem;
		ds.explosion = explosion;
		{
			const char* bone = b[i].name ? b[i].name : "";
			bool head = strstr(bone, "Head") || strstr(bone, "Neck");
			float total = dmg * pellets;
			bool muscles = g_cfg.muscles && g_cfg.musclesOnDeath && !elem; // la facon de mourir passe par les muscles
			ds.headWound=head;
			float severity=total/fmaxf(1.f,g_cfg.balanceMaxDamage);
			HitRegion region=head?HitRegion::Head:IsLegBone(bone)?HitRegion::Leg:IsArmBone(bone)?HitRegion::Arm:HitRegion::Torso;
			ds.motion=ChooseDeathMotion(region,severity,float(rand())/RAND_MAX);
			ds.attackerID = RefID(attacker);
			int woundSide = SideOf(bone);
			if (woundSide >= 0 && IsLegBone(bone)) ds.hitLeg = (char)(woundSide + 1);
			if (woundSide >= 0 && IsArmBone(bone)) ds.hitArm = (char)(woundSide + 1);
			ds.limp = g_cfg.headshotLimp && head && !elem && !explosion;
			if (muscles && !ds.limp)
			{
				if (g_cfg.grab && !explosion && IsHumanoid(b, n) && Chance(g_cfg.grabChance))
				{
					ds.grab = true;
					snprintf(ds.wound, sizeof(ds.wound), "%s", bone);
					ds.woundLocal = ToLocal(b[i].rb, p - BodyCenter(b[i].rb));
					// la main du cote oppose a un bras touche ; sinon au hasard
					ds.grabHand = strstr(bone, " L ") ? 1 : strstr(bone, " R ") ? 0 : (rand() & 1);
				}
				if (g_cfg.balance && !explosion && total < g_cfg.balanceMaxDamage)
				{
					ds.balance = true;
					float r=g_cfg.adaptiveDeaths?ds.motion.timeBias:float(rand())/RAND_MAX;
					ds.upTime=g_cfg.balanceTimeMin+r*(g_cfg.balanceTimeMax-g_cfg.balanceTimeMin);
					deathPush *= g_cfg.balancePushMult; // la balle le deseguilibre au lieu de le jeter : il titube
				}
				ds.writhe = g_cfg.writhe && !explosion && total < g_cfg.writheMaxDamage && Chance(g_cfg.writheChance);
			}
		}
		// Photographier le squelette AVANT la poussee / transition en ragdoll.
		MuscleTask snapshot={}; snapshot.ref=target; snapshot.refID=RefID(target);
		const MuscleTask* prePose=nullptr;
		if(!corpse&&g_cfg.muscles&&g_cfg.musclesOnDeath&&(fatal||g_cfg.deferFatal)&&!ds.limp&&!elem&&!explosion)
		{
			CapturePoseFromBodies(snapshot,b,n);
			if(g_cfg.adaptiveDeaths&&!creature&&ds.balance&&(!snapshot.standingPose||AirborneAtImpact(movement.z,snapshot.h0,Len(GravityOf(b[ChestOf(b,n)].rb)))))
			{
				snapshot.standingPose=false;snapshot.h0=0.f;
				ds.balance=false;ds.upTime=0.f;deathPush=push*g_cfg.fatalMult;
			}
			prePose=&snapshot;
		}
		if (fatal)
		{
			reaction = ds.limp ? "meurt, s'effondre net" : ds.balance ? "agonie debout" : elem == kElem_Fire ? "meurt en feu"
				: elem == kElem_Shock ? "meurt electrocute" : explosion ? "meurt, projete" : "meurt";
		}
		else if (standing && canKnock && charge >= knockAt)
		{
			float scale = charge / fmaxf(knockAt,1.f);
			if (scale > g_cfg.knockForceMax) scale = g_cfg.knockForceMax;
			void* srcRef = explosion && proj ? proj : attacker;
			V3 srcGame = srcRef ? Load3(srcRef, refr::kPos) : (p - dir) * 7.f;
			if (g_cfg.recoveryAssist && !creature && !explosion && !elem) StartMuscles(target,false,dir,&ds,true,true);
			else for(MuscleTask& task:g_muscles) if(task.ref==target && task.refID==RefID(target) && !task.dying) task.refID=0;
			// Photographier le point AVANT KnockDown : le moteur peut remplacer les corps.
			char bone[32]; snprintf(bone,sizeof(bone),"%s",b[i].name?b[i].name:"Bip01 Spine2");
			V3 local=ToLocal(b[i].rb,p-BodyCenter(b[i].rb));
			KnockDown(target, srcGame, g_cfg.knockForce * scale * size * (explosion ? g_cfg.explosionKnockMult : 1.f));
			QueuePush(target,"Chute",bone,dir*(push*g_cfg.knockLocalShare),local,carry,&ds,prePose);
			if(g_cfg.deferFatal) QueuePush(target,"Mort",bone,dir*deathPush,local,deathCarry,&ds,prePose);
			st.charge=0.f;
			if(g_cfg.verbose) Log("Renversement %08X : impulsion differee (sans double application)",RefID(target));
			return;
		}
		else if (standing && !creature && g_cfg.nativeFeedback && g_cfg.livingBalance && !explosion && !elem
			&& charge>=0.5f*staggerAt && RequestLiveFeedback(target,dir,ds))
		{
			// Ne pas reutiliser les corps apres activation. La boucle principale activera puis relira le squelette.
			V3 local=ToLocal(b[i].rb,p-BodyCenter(b[i].rb));
			QueuePush(target,"Feedback",b[i].name,dir*push,local,{0,0,0},&ds);
			if(g_cfg.deferFatal) QueuePush(target,"Mort",b[i].name,dir*deathPush,local,deathCarry,&ds,prePose);
			return;
		}
		else if (standing && canStagger && (charge >= staggerAt || elemStagger) && g_staggerGroup != 0xFFFFFFFF
			&& ReactionNow() - st.lastStagger > (DWORD)(g_cfg.staggerCooldown * 1000.f))
		{
			if (PlayAnimGroup(target, g_staggerGroup)) { st.lastStagger = ReactionNow(); reaction = "titube"; }
		}

		// Poussee tout de suite : sur un vivant seulement si living ; a la mort, si le ragdoll est deja la
		bool deathReady=DeathPhysicsReady(b,n,IsDead(target));
		int pushed=0;
		if((fatal&&corpse)||(!fatal&&living)) pushed=PushBodyAndNeighbours(b,n,i,dir*push,p);
		else if(fatal&&deathReady)
		{
			PreserveCarry(b,n,deathCarry);
			int part=Dyn(b,i)?i:ChestOf(b,n);
			pushed=PushBodyAndNeighbours(b,n,part,dir*deathPush,part==i?p:BodyCenter(b[part].rb));
		}
		bool deferred = false;
		if (corpse)
			reaction = agony ? "agonie : encaisse la balle" : "cadavre : poussee seulement";
		else if (fatal && pushed)
		{
			// deja en ragdoll au moment du coup fatal : elan et muscles tout de suite
			MarkDeathImpulse(target);
			CancelPendingDeath(target);
			StartMuscles(target,true,deathCarry+dir,&ds,false,false,prePose);
		}
		else if (!fatal && standing && pushed && g_cfg.livingBalance && !explosion && !elem
			&& Dyn(b, ChestOf(b, n)) && Dyn(b, PelvisOf(b, n))
			&& Dyn(b, FindBody(b, n, "Bip01 L Foot")) && Dyn(b, FindBody(b, n, "Bip01 R Foot"))
			&& Dyn(b, FindBody(b, n, "Bip01 L Calf")) && Dyn(b, FindBody(b, n, "Bip01 R Calf")))
		{
			StartMuscles(target, false, dir, &ds);
		}
		if (!corpse && g_cfg.deferFatal && (!pushed||!fatal))
		{
			// gardee jusqu'au ragdoll de mort ; sans effet si le PNJ est encore vivant a ce moment-la
			QueuePush(target,"Mort",b[i].name,dir*deathPush,ToLocal(b[i].rb,p-BodyCenter(b[i].rb)),deathCarry,&ds,prePose,false,fatal);
			deferred = fatal;
		}
		if (g_cfg.verbose)
			Log("Coup sur %s %08X par %08X : %s%s%s%s, degats %.1f x%d, drapeaux %X, os %s (%s), force %.1f, "
				"charge %.1f (seuils %.0f / %.0f, taille %.2f) -> %s, poussee %.1f, %d corps pousses%s",
				creature ? "creature" : "PNJ", RefID(target), RefID(attacker), explosion ? "explosion" : melee ? "melee" : "tir",
				elem ? " de " : "", ElementName(elem), fatal ? " FATAL" : "",
				dmg, pellets, flags, b[i].name ? b[i].name : "?", hk::MotionName(At<UInt8>(b[i].rb, hk::kMotionType)),
				force, charge, staggerAt, knockAt, size, reaction, fatal ? deathPush : push, pushed,
				deferred ? " (mis en attente du ragdoll de mort)"
				: pushed || !living || fatal ? "" : " (corps animes : le Ragdoll Feedback ne les a pas rendus dynamiques)");
	}

	// Etape 6 : PNJ vivants en feu ou electrocutes. Si le Ragdoll Feedback rend leurs corps dynamiques, les mains
	// battent (feu) ou le haut du corps tremble (courant). Sinon il ne reste que le titubement du premier coup.
	void UpdateLiving()
	{
		if(g_clock.discontinuity) return;
		DWORD now=ReactionNow();
		for (ActorState& s : g_states)
		{
			bool burning = s.burnUntil > now, shocked = s.shockUntil > now;
			if (!s.refID || (!burning && !shocked)) continue;
			void* ref = forms::LookupByID(s.refID);
			if (!ref || ref != s.ref) { s = ActorState{}; continue; }
			if (!IsActor(ref) || IsDead(ref) || KnockedState(ref) != 0) continue;
			Body b[kMaxBodies];
			int n = CollectBodies(ref, b);
			if (burning && now >= s.nextFlail)
			{
				s.nextFlail = now + (DWORD)(g_cfg.flailTimer * 1000.f);
				// humain : avant-bras et mains ; creature : le bout de chaque membre
				int ends[8];
				int ne = 0;
				if (IsHumanoid(b, n))
				{
					for (const char* limb : {"Bip01 L Forearm", "Bip01 R Forearm", "Bip01 L Hand", "Bip01 R Hand"})
						if ((ends[ne] = FindBody(b, n, limb)) >= 0) ++ne;
				}
				else ne = LimbEnds(b, n, ChestOf(b, n), ends, 8);
				for (int j = 0; j < ne; ++j)
					ApplyImpulse(b[ends[j]].rb, RandomDir() * g_cfg.livingFlail, BodyCenter(b[ends[j]].rb));
			}
			if (shocked)
			{
				// torse et racines des membres (tete et bras chez l'humain)
				int chest = ChestOf(b, n);
				int parts[9];
				int np = LimbRoots(b, n, chest, PelvisOf(b, n), parts, 8);
				if (chest >= 0) parts[np++] = chest;
				s.shockPhase+=g_clock.dt;
				for(int j=0;j<np;++j)
				{
					int k=parts[j];
					if(!Dyn(b,k)) continue;
					if(g_cfg.adaptiveDeaths)
					{
						int p=b[k].parent;
						if(p<0||p>=n||!ContactMotionKnown(b[p].rb)) continue;
						V3 J=OscillationImpulse(s.refID^(0x9e3779b9u*(k+1)),s.shockPhase,g_clock.dt,g_cfg.livingShake);
						if(Len(J)>1e-6f) ApplyContactPair(b[k].rb,b[p].rb,J,BodyCenter(b[k].rb));
					}
					else ApplyImpulse(b[k].rb,RandomDir()*(g_cfg.livingShake*g_clock.dt*60.f),BodyCenter(b[k].rb));
				}
			}
		}
	}

	// xNVSE EventManager.cpp : OnDeath = HandleEvent(eventID, source, object).
	// Si aucun OnHit exploitable n'a ete recu, activer les muscles sans inventer un choc.
	void OnDeath(void* /*thisObj*/,void* parameters)
	{
		if(!g_cfg.enabled||!g_cfg.adaptiveDeaths||!g_cfg.muscles||!g_cfg.musclesOnDeath||!parameters) return;
		__try
		{
			void* target=((void**)parameters)[0];
			if(!IsActor(target)||(target==Player()&&!g_cfg.reactPlayer)) return;
			if(At<UInt8>(target,form::kTypeID)==form::kType_Creature&&(!g_cfg.creatures||!g_cfg.creatureMuscles)) return;
			if(DeathImpulseApplied(target)) return;
			for(const MuscleTask& task:g_muscles) if(task.refID&&task.ref==target&&task.dying) return;
			for(PendingPush& p:g_pending)
			{
				if(!p.refID||p.ref!=target||p.refID!=RefID(target)||!p.what||strcmp(p.what,"Mort")) continue;
				if(p.noImpact||FreshDeathCandidate(p.confirmedFatal,ReactionNow()-p.start))
				{
					p.confirmedFatal=true;return;
				}
				// Le candidat perime est remplace par le profil sans impact ci-dessous.
			}
			Body b[kMaxBodies]; int n=CollectBodies(target,b);
			int chest=ChestOf(b,n);
			DeathStyle ds={}; ds.motion=ChooseDeathMotion(HitRegion::Torso,0.5f,float(rand())/RAND_MAX);
			ds.writhe=g_cfg.writhe&&Chance(g_cfg.writheChance);
			MuscleTask pose={}; pose.ref=target; pose.refID=RefID(target);
			if(n>0) CapturePoseFromBodies(pose,b,n);
			// Pas de maintien debout invente pour une mort script, chute, etc.
			const char* name=chest>=0?b[chest].name:"Bip01 Spine2";
			QueuePush(target,"Mort",name,{0,0,0},{0,0,0},{0,0,0},&ds,n>0?&pose:nullptr,true);
			if(g_cfg.verbose) Log("Mort de %08X : sans impact connu, muscles seuls",RefID(target));
		}
		__except(EXCEPTION_EXECUTE_HANDLER) { Log("ERREUR : OnDeath %08X",GetExceptionCode()); }
	}

	void OnHit(void* /*thisObj*/, void* parameters)
	{
		if (!g_cfg.enabled || !parameters) return;
		__try
		{
			void** args = (void**)parameters;
			void* a0 = args[0];
			void* a1 = args[1];
			// xNVSE passe (victime, attaquant) ; on verifie avec les donnees de coup.
			void* target = a0;
			void* attacker = a1;
			if (!IsActor(target) || (IsActor(a1) && HitDataOf(a1) && At<void*>(HitDataOf(a1), hit::kTarget) == a1
				&& !(HitDataOf(a0) && At<void*>(HitDataOf(a0), hit::kTarget) == a0)))
			{
				target = a1;
				attacker = a0;
			}
			if (!IsActor(target)) return;
			if (target == Player() && !g_cfg.reactPlayer) return;
			if (At<UInt8>(target, form::kTypeID) == form::kType_Creature && !g_cfg.creatures) return;
			React(target, attacker);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			Log("ERREUR : exception %08X pendant OnHit", GetExceptionCode());
		}
	}

	// ------------------------------------------------------------------ touches de test
	bool GameHasFocus()
	{
		DWORD pid = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &pid);
		return pid == GetCurrentProcessId();
	}

	bool Pressed(int vk, bool& wasDown)
	{
		bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
		bool edge = down && !wasDown;
		wasDown = down;
		return edge;
	}

	void* CrosshairActor()
	{
		void* im = *(void**)ui::kAddr_InterfaceManager;
		void* ref = im ? At<void*>(im, ui::kCrosshairRef) : nullptr;
		return IsActor(ref) ? ref : nullptr;
	}

	void TestPush(void* target)
	{
		Body b[kMaxBodies];
		int n = CollectBodies(target, b);
		if (!n) { Log("F7 : aucun corps physique sur %08X", RefID(target)); return; }
		int i = ChestOf(b, n);
		if (i < 0) i = 0;
		V3 p = BodyCenter(b[i].rb);
		V3 from = Load3(Player(), refr::kPos) * hk::kGameToHavok;
		V3 dir = p - from;
		dir.z = 0.f;
		dir = Norm(dir);
		dir.z = g_cfg.up;
		dir = Norm(dir);
		int pushed = PushBodyAndNeighbours(b, n, i, dir * g_cfg.testPush, p);
		Log("F7 : poussee %.0f sur %s de %08X, %d corps pousses (%s)", g_cfg.testPush, b[i].name ? b[i].name : "?",
			RefID(target), pushed, hk::MotionName(At<UInt8>(b[i].rb, hk::kMotionType)));
	}

	void PollKeys()
	{
		static bool dumpDown = false, pushDown = false;
		bool focus = GameHasFocus();
		bool dump = Pressed(g_cfg.keyDump, dumpDown) && focus;
		bool push = Pressed(g_cfg.keyPush, pushDown) && focus;
		if (!dump && !push) return;
		__try
		{
			void* target = CrosshairActor();
			if (!target) { Log("Touche de test : aucun acteur sous le viseur"); return; }
			if (dump) DumpBodies(target);
			if (push) { TestPush(target); DumpBodies(target); }
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			Log("ERREUR : exception %08X pendant une touche de test", GetExceptionCode());
		}
	}

	// ------------------------------------------------------------------ messages NVSE
	bool DataFileExists(const char* relative)
	{
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%sData\\%s", g_gameDir, relative);
		return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
	}

	// Etape 8 : mods qui font le meme travail. Sous Mod Organizer, seuls les mods actives sont visibles dans Data.
	void CheckOtherMods()
	{
		if (DataFileExists("Ragdolls.esm"))
			Log("ATTENTION : Ragdolls.esm est present. Ce mod le remplace : desactive Ragdolls pour eviter deux reactions "
				"a la mort et deux reglages du Ragdoll Feedback.");
		g_explosionReactions = DataFileExists("NVSE\\Plugins\\Scripts\\ln_ExplosionReactions.txt");
		if (g_explosionReactions)
			Log("Explosion Reactions detecte : %s", g_cfg.yieldExplosionReactions
				? "les PNJ vivants touches par une explosion jouent ses animations, sans titubement ni chute de notre part"
				: "bYieldToExplosionReactions=0 : nos titubements et chutes s'ajoutent aux siennes");
	}

	void OnMessage(NVSEMessagingInterface::Message* msg)
	{
		switch (msg->type)
		{
		case NVSEMessagingInterface::kMessage_PostLoad:
			if (g_events && g_events->SetNativeEventHandler("OnHit", OnHit))
				Log("Ecoute de l'evenement OnHit : ok");
			else
				Log("ERREUR : impossible d'ecouter OnHit (xNVSE trop ancien ?)");
			if(g_events&&g_events->SetNativeEventHandler("OnDeath",OnDeath)) Log("Ecoute OnDeath : ok");
			else Log("OnDeath indisponible : reactions OnHit seules");
			break;
		case NVSEMessagingInterface::kMessage_DeferredInit:
			Log("Reglages natifs [RagdollAnim] (avant -> apres) :");
			ApplyGameSettings();
			CheckOtherMods();
			__try { FindAnimGroups(); }
			__except (EXCEPTION_EXECUTE_HANDLER) { Log("ERREUR : table des groupes d'animation illisible"); }
			break;
		case NVSEMessagingInterface::kMessage_PreLoadGame:
		case NVSEMessagingInterface::kMessage_ExitToMainMenu:
		case NVSEMessagingInterface::kMessage_NewGame:
			ClearPending();
			ClearMuscles();
			memset(g_states,0,sizeof(g_states));
			g_clock = ReactionClock{};
			break;
		case NVSEMessagingInterface::kMessage_PostLoadGame:
			LoadConfig(); // relu a chaque chargement de partie, pour regler sans relancer le jeu
			ApplyGameSettings();
			ClearPending();
			ClearMuscles();
			memset(g_states,0,sizeof(g_states));
			g_clock = ReactionClock{};
			break;
		case NVSEMessagingInterface::kMessage_MainGameLoop:
			CheckIniChanged();
			if (!g_cfg.enabled)
			{
				ClearPending();
				ClearMuscles();
				memset(g_states,0,sizeof(g_states));
				break;
			}
			ReadGameClock();
			if (g_clock.dt <= 0.f) break;
			PollKeys();
			__try { ProcessPending(); }
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
				Log("ERREUR : exception %08X pendant une poussee differee", GetExceptionCode());
				ClearPending();
			}
			__try { if (g_cfg.livingReactions) UpdateLiving(); }
			__except (EXCEPTION_EXECUTE_HANDLER) { Log("ERREUR : exception %08X pendant feu / electricite", GetExceptionCode()); }
			__try { UpdateMuscles(); }
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
				Log("ERREUR : exception %08X pendant les muscles", GetExceptionCode());
				ClearMuscles();
			}
			break;
		}
	}
}

extern "C"
{
	__declspec(dllexport) bool NVSEPlugin_Query(const NVSEInterface* nvse, PluginInfo* info)
	{
		info->infoVersion = PluginInfo::kInfoVersion;
		info->name = kPluginName;
		info->version = kPluginVersion;
		if (nvse->isEditor) return false; // rien a faire dans le GECK
		return nvse->runtimeVersion == kRuntime_1_4_0_525;
	}

	__declspec(dllexport) bool NVSEPlugin_Load(NVSEInterface* nvse)
	{
		snprintf(g_gameDir, sizeof(g_gameDir), "%s", nvse->GetRuntimeDirectory ? nvse->GetRuntimeDirectory() : "");
		char logPath[MAX_PATH];
		snprintf(logPath, sizeof(logPath), "%sNVReactiveRagdoll.log", g_gameDir);
		g_log = _fsopen(logPath, "w", _SH_DENYWR);
		// Data\Config\ : c'est la que le menu MCM (MCM Extender) lit et ecrit. Ancienne place (0.1.0) acceptee.
		snprintf(g_iniPath, sizeof(g_iniPath), "%sData\\Config\\NVReactiveRagdoll.ini", g_gameDir);
		if (GetFileAttributesA(g_iniPath) == INVALID_FILE_ATTRIBUTES)
		{
			char old[MAX_PATH];
			snprintf(old, sizeof(old), "%sData\\NVSE\\Plugins\\NVReactiveRagdoll.ini", g_gameDir);
			if (GetFileAttributesA(old) != INVALID_FILE_ATTRIBUTES) snprintf(g_iniPath, sizeof(g_iniPath), "%s", old);
		}

		Log("NV Reactive Ragdoll %s, xNVSE %08X, jeu %08X", kVersionName, nvse->nvseVersion, nvse->runtimeVersion);
		srand(GetTickCount());
		LoadConfig();

		g_handle = nvse->GetPluginHandle();
		g_messaging = (NVSEMessagingInterface*)nvse->QueryInterface(kInterface_Messaging);
		g_events = (NVSEEventManagerInterface*)nvse->QueryInterface(kInterface_EventManager);
		if (!g_messaging || !g_messaging->RegisterListener(g_handle, "NVSE", OnMessage))
		{
			Log("ERREUR : interface de messages NVSE indisponible");
			return false;
		}
		if (!g_events) Log("ERREUR : interface d'evenements xNVSE indisponible (xNVSE 6.1+ requis)");
		return true;
	}
}

#ifdef RR_TEST
#include "tests.inl"
#endif
