// Programme de test (test.cmd) : fait tourner les vrais calculs du plugin sur des corps simules, hors du jeu.
// Inclus a la fin de main.cpp quand RR_TEST est defini. Verifie les signes et la stabilite des muscles, de la
// retenue et des pas. Il n'y a ni articulations ni decor : le sol est un plan ideal sous les pieds d'appui.
// Ca ne remplace pas le test en jeu.
namespace
{
	struct FakeBody { alignas(16) UInt8 mem[0x220]; };

	void InitBody(FakeBody& f, V3 pos, float mass, float inertia)
	{
		memset(f.mem, 0, sizeof(f.mem));
		At<UInt8>(f.mem, hk::kMotionType) = hk::kBox;
		float* r = &At<float>(f.mem, hk::kRotation);
		r[0] = 1.f; r[5] = 1.f; r[10] = 1.f; // colonnes (1,0,0) (0,1,0) (0,0,1), 4 floats par colonne
		float* c = &At<float>(f.mem, hk::kCenterOfMass);
		c[0] = pos.x; c[1] = pos.y; c[2] = pos.z;
		float* ii = &At<float>(f.mem, hk::kInvInertia);
		ii[0] = ii[1] = ii[2] = 1.f / inertia;
		At<float>(f.mem, hk::kInvMass) = 1.f / mass;
	}

	void SetRot(FakeBody& f, const M3& m)
	{
		for (int c = 0; c < 3; ++c)
		{
			float* col = &At<float>(f.mem, hk::kRotation + 0x10 * c);
			col[0] = m.c[c].x; col[1] = m.c[c].y; col[2] = m.c[c].z;
		}
	}

	M3 AxisAngle(V3 axis, float a)
	{
		axis = Norm(axis);
		M3 m;
		V3 e[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
		for (int c = 0; c < 3; ++c) // Rodrigues
			m.c[c] = e[c] * cosf(a) + Cross(axis, e[c]) * sinf(a) + axis * (Dot(axis, e[c]) * (1.f - cosf(a)));
		return m;
	}

	// un pas de temps : position et rotation suivent les vitesses (vitesse angulaire dans le repere du monde)
	void Integrate(FakeBody& f, float dt)
	{
		float* c = &At<float>(f.mem, hk::kCenterOfMass);
		V3 v = Load3(f.mem, hk::kLinVelocity), w = Load3(f.mem, hk::kAngVelocity);
		c[0] += v.x * dt; c[1] += v.y * dt; c[2] += v.z * dt;
		float a = Len(w) * dt;
		if (a > 1e-7f) SetRot(f, Mul(AxisAngle(w, a), RotOf(f.mem)));
	}

	int g_failed = 0;
	void Check(bool ok, const char* what, float value)
	{
		printf("%s  %-58s %g\n", ok ? "ok    " : "ECHEC ", what, value);
		if (!ok) ++g_failed;
	}

	// humain simplifie : bassin, poitrine, deux mollets, deux pieds. h0 = 10, pieds ecartes de 3.
	struct Dummy
	{
		FakeBody body[6];
		Body b[6];
		MuscleTask m;
		Dummy()
		{
			const char* names[6] = {"Bip01 Pelvis", "Bip01 Spine2", "Bip01 L Calf", "Bip01 R Calf", "Bip01 L Foot", "Bip01 R Foot"};
			V3 pos[6] = {{0, 0, 10}, {0, 0, 14}, {-1.5f, 0, 4}, {1.5f, 0, 4}, {-1.5f, 0, 0}, {1.5f, 0, 0}};
			float mass[6] = {15, 35, 4, 4, 1.5f, 1.5f};
			int parent[6] = {-1, 0, 0, 0, 2, 3};
			for (int k = 0; k < 6; ++k)
			{
				InitBody(body[k], pos[k], mass[k], mass[k]);
				b[k] = {names[k], body[k].mem, parent[k]};
			}
			memset(&m, 0, sizeof(m));
			m.h0 = 10.f;
			m.stanceWidth = 3.f;
			m.stepFoot = -1;
			m.fallDir = {0, 1, 0};
			m.legPower[0] = m.legPower[1] = 1.f;
		}
		// une image : controleur, gravite, sol ideal sous les pieds d'appui, integration
		bool Step(float t, float dt, float vital, const char*& why)
		{
			bool touched[kMaxBodies] = {};
			bool ok = BalanceHumanoid(m, b, 6, 1, 0, t, dt, vital, (DWORD)(1000 + t * 1000.f), touched, why);
			for (int k = 0; k < 6; ++k)
			{
				AddLinVel(body[k].mem, V3{0, 0, -9.8f * dt});
				bool leg = k >= 2;
				int side = (k - 2) % 2;
				float* v = &At<float>(body[k].mem, hk::kLinVelocity);
				if (leg && side != m.stepFoot) v[0] = v[1] = v[2] = 0.f; // jambe d'appui : tenue par le sol
				Integrate(body[k], dt);
			}
			return ok;
		}
		float Height() { return BodyCenter(body[0].mem).z; }
	};
}

int main()
{
	const float dt = 1.f / 60.f;
	const float T0 = sqrtf(10.f / 9.8f); // temps naturel du mannequin (h0 = 10, g = 9,8)

	// 1. rotation -> axe x angle
	V3 rv = RotVec(AxisAngle({0, 0, 1}, 0.5f));
	Check(fabsf(rv.z - 0.5f) < 1e-4f && fabsf(rv.x) + fabsf(rv.y) < 1e-4f, "RotVec : 0,5 rad autour de z", rv.z);

	// 2. muscle d'articulation : l'os revient vers sa pose par rapport a un parent incline, lui-meme libre
	{
		FakeBody parent, child;
		InitBody(parent, {0, 0, 0}, 30.f, 30.f);
		InitBody(child, {0, 0, 1}, 3.f, 3.f);
		M3 rp = AxisAngle({1, 2, 3}, 0.7f), rel = AxisAngle({-2, 1, 0.5f}, 0.4f);
		SetRot(parent, rp);
		SetRot(child, Mul(Mul(rp, rel), AxisAngle({0, 1, 1}, 1.2f))); // 1,2 rad d'ecart avec sa pose
		float worst = 0.f;
		for (int i = 0; i < 180; ++i)
		{
			JointMuscle(child.mem, parent.mem, rel, {0, 0, 0}, 30.f, 6.f, 8.f, dt);
			Integrate(parent, dt);
			Integrate(child, dt);
			float w = Len(Load3(child.mem, hk::kAngVelocity));
			if (w > worst) worst = w;
		}
		float err = Len(RotVec(Mul(Mul(RotOf(parent.mem), rel), Tr(RotOf(child.mem)))));
		Check(err < 0.05f, "muscle d'articulation : ecart restant apres 3 s (rad)", err);
		Check(worst < 20.f, "muscle d'articulation : vitesse maximale (rad/s)", worst);
	}

	// 3. ressort entre deux os (main, pied) : la distance a la cible tombe a presque rien
	{
		Dummy d;
		V3 target = {3, 2, 6};
		for (int i = 0; i < 120; ++i)
		{
			PullBody(d.b, 4, 0, target, 300.f, 35.f, 10.f, 1.f, dt);
			Integrate(d.body[4], dt);
			Integrate(d.body[0], dt);
		}
		float left = Len(target - BodyCenter(d.body[4].mem));
		Check(left < 0.3f, "ressort : distance a la cible apres 2 s", left);
	}

	// 4. geometrie
	V3 turn = TurnTo({1, 0, 0}, {0, 1, 0}, 3.14159f);
	Check(fabsf(turn.z - 1.5708f) < 1e-3f, "TurnTo : x vers y = quart de tour autour de z", turn.z);
	float capped = Len(TurnTo({1, 0, 0}, {-1, 0.01f, 0}, 1.f));
	Check(fabsf(capped - 1.f) < 1e-3f, "TurnTo : limite a 1 rad", capped);
	V3 cl;
	float dist = DistToSegmentXY({0, 5, 0}, {-2, 0, 0}, {2, 0, 0}, cl);
	Check(fabsf(dist - 5.f) < 1e-4f && fabsf(cl.x) < 1e-4f, "distance a un segment", dist);

	// 5. debout : parti 10 % trop bas, il remonte a sa hauteur, sans pas et sans perdre l'equilibre
	{
		Dummy d;
		for (int k = 0; k < 2; ++k) At<float>(d.body[k].mem, hk::kCenterOfMass + 8) -= 1.f;
		const char* why = "";
		bool ok = true;
		float low = 100.f, high = 0.f;
		for (int i = 0; i < 180 && ok; ++i)
		{
			ok = d.Step(i * dt, dt, 1.f, why);
			if (i > 90) { low = d.Height() < low ? d.Height() : low; high = d.Height() > high ? d.Height() : high; }
		}
		Check(ok, "debout : garde l'equilibre 3 s", ok ? 1.f : 0.f);
		Check(fabsf(low - 10.f) < 0.3f && fabsf(high - 10.f) < 0.3f, "debout : hauteur du bassin (attendue 10)", d.Height());
		Check(d.m.steps == 0, "debout : aucun pas", (float)d.m.steps);
	}

	// 6. petite poussee : il se retient sans faire de pas et revient au-dessus de ses pieds
	{
		Dummy d;
		for (int k = 0; k < 2; ++k) At<float>(d.body[k].mem, hk::kLinVelocity + 4) = 0.08f * 10.f / T0;
		const char* why = "";
		bool ok = true;
		for (int i = 0; i < 300 && ok; ++i) ok = d.Step(i * dt, dt, 1.f, why);
		Check(ok && d.m.steps == 0, "petite poussee : se retient sans pas", (float)d.m.steps);
		Check(fabsf(BodyCenter(d.body[0].mem).y) < 0.5f, "petite poussee : revenu au-dessus de ses pieds (y)", BodyCenter(d.body[0].mem).y);
	}

	// 7. forte poussee : il fait un pas, du bon cote (vers +y)
	{
		Dummy d;
		for (int k = 0; k < 2; ++k) At<float>(d.body[k].mem, hk::kLinVelocity + 4) = 0.6f * 10.f / T0;
		const char* why = "";
		bool ok = true;
		float footY = 0.f;
		for (int i = 0; i < 90 && ok; ++i)
		{
			ok = d.Step(i * dt, dt, 1.f, why);
			for (int f = 4; f < 6; ++f) footY = BodyCenter(d.body[f].mem).y > footY ? BodyCenter(d.body[f].mem).y : footY;
		}
		Check(d.m.steps >= 1, "forte poussee : fait au moins un pas", (float)d.m.steps);
		Check(footY > 2.f, "forte poussee : le pied part du cote ou il tombe (y du pied)", footY);
	}

	// 8. sans forces : ses jambes plient et il perd l'equilibre
	{
		Dummy d;
		const char* why = "";
		bool ok = true;
		int i = 0;
		for (; i < 240 && ok; ++i) ok = d.Step(i * dt, dt, 0.2f, why);
		Check(!ok, "sans forces : il tombe (secondes)", i * dt);
		printf("        raison : %s\n", why);
	}

	// 9. jambe touchee : il s'affaisse un peu mais tient sur l'autre
	{
		Dummy d;
		d.m.legPower[0] = g_cfg.woundedLimb;
		const char* why = "";
		bool ok = true;
		for (int i = 0; i < 120 && ok; ++i) ok = d.Step(i * dt, dt, 1.f, why);
		Check(ok && d.Height() < 9.95f && d.Height() > 8.f, "jambe touchee : il s'affaisse un peu mais tient", d.Height());
	}

	// 10. plafond des reactions : une impulsion interne conserve la quantite de mouvement,
	// meme lorsque les jambes sont legeres et que le plafond de 10 g s'applique.
	{
		Dummy d;
		for (int k = 2; k < 6; ++k) At<float>(d.body[k].mem, hk::kInvMass) = 10.f;
		bool touched[kMaxBodies] = {};
		const char* why = "";
		bool ok = BalanceHumanoid(d.m, d.b, 6, 1, 0, 0.f, dt, 1.f, 1000, touched, why);
		V3 momentum = {0, 0, 0};
		for (int k = 0; k < 6; ++k)
			momentum = momentum + Load3(d.body[k].mem, hk::kLinVelocity) * MassOf(d.body[k].mem);
		float dv = Len(Load3(d.body[4].mem, hk::kLinVelocity));
		Check(ok && Len(momentum) < 1e-3f, "plafond des jambes : quantite de mouvement conservee", Len(momentum));
		Check(dv > 0.f && dv <= 10.f * 9.8f * dt + 1e-4f, "plafond des jambes : acceleration maximale", dv);
	}

	// 11. contact natif : seul un corps externe de l'environnement est accepte.
	{
		Dummy d;
		FakeBody floor;
		InitBody(floor, {0, 0, 0}, 100.f, 100.f);
		UInt8 world[32] = {};
		At<void*>(floor.mem, hkworld::kWorldOfObject) = world;
		At<void*>(d.body[4].mem, hkworld::kWorldOfObject) = world;
		At<void*>(d.body[1].mem, hkworld::kWorldOfObject) = world;
		At<UInt8>(floor.mem, hk::kCollisionType) = 1;
		At<UInt8>(floor.mem, hk::kLayerType) = 13;
		At<UInt8>(d.body[1].mem, hk::kCollisionType) = 1;
		At<UInt8>(d.body[1].mem, hk::kLayerType) = 1;
		alignas(16) UInt8 contact[hk::kContactStride] = {};
		At<UInt8*>(contact, hk::kContactBody) = floor.mem;
		At<const UInt8*>(d.body[4].mem, hk::kContactsArr) = contact;
		At<UInt16>(d.body[4].mem, hk::kContactsSize) = 1;
		At<UInt16>(d.body[4].mem, hk::kContactsCap) = 1;
		Check(HasSupportContact(d.b, 6, d.body[4].mem), "contact : terrain externe accepte", 1.f);
		At<UInt8>(floor.mem, hk::kLayerType) = 8;
		Check(!HasSupportContact(d.b, 6, d.body[4].mem), "contact : autre acteur refuse", 0.f);
		At<UInt8*>(contact, hk::kContactBody) = d.body[1].mem;
		Check(!HasSupportContact(d.b, 6, d.body[4].mem), "contact : propre squelette refuse", 0.f);
		At<UInt16>(d.body[4].mem, hk::kContactsSize) = 2;
		Check(!HasSupportContact(d.b, 6, d.body[4].mem), "contact : taille incoherente refusee", 0.f);
	}

	// 12. hauteur de reception : les marches praticables sont suivies, les vides et murs refuses.
	{
		float z = 0.f;
		Check(LandingHeight(1.f, 0.f, 2.f, 10.f, z) && fabsf(z - 3.f) < 1e-5f, "pas : hauteur de marche conservee", z);
		Check(LandingHeight(1.f, 0.f, -2.f, 10.f, z) && fabsf(z + 1.f) < 1e-5f, "pas : descente praticable", z);
		Check(!LandingHeight(1.f, 0.f, 4.f, 10.f, z), "pas : marche trop haute refusee", z);
		Check(!LandingHeight(1.f, 0.f, -5.f, 10.f, z), "pas : vide trop profond refuse", z);
	}

	// 13. l'horloge ne consomme pas la reaction pendant une pause, borne les blocages.
	{
		ReactionClock clock;
		DWORD start = clock.Now();
		for (int i=0; i<60; ++i) clock.Advance(1.f/60.f,false);
		Check(clock.Now()-start >= 999 && clock.Now()-start <= 1001, "horloge : 60 images = une seconde", float(clock.Now()-start));
		DWORD before = clock.Now();
		clock.Advance(10.f,true);
		Check(clock.Now()==before && clock.dt==0.f, "horloge : pause", float(clock.Now()-before));
		clock.Advance(10.f,false);
		Check(clock.Now()-before<=51 && clock.dt<=0.05f, "horloge : blocage borne", float(clock.Now()-before));
	}

	// 14. demi-tour et changement de vitesse angulaire avec inerties anisotropes.
	{
		V3 v=RotVec(AxisAngle({1,2,3},3.14159265f));
		Check(fabsf(Len(v)-3.14159265f)<0.002f,"RotVec : demi-tour",Len(v));
		Check(fabsf(Len(TurnTo({1,0,0},{-1,0,0},1.f))-1.f)<1e-4f,"TurnTo : antiparallele",Len(TurnTo({1,0,0},{-1,0,0},1.f)));
		FakeBody child,parent;
		InitBody(child,{0,0,1},2.f,2.f); InitBody(parent,{0,0,0},5.f,5.f);
		At<float>(child.mem,hk::kInvInertia+4)=0.2f; At<float>(child.mem,hk::kInvInertia+8)=0.1f;
		SetRot(child,AxisAngle({1,2,3},0.7f));
		V3 want={1.f,-0.5f,0.25f};
		bool ok=ApplyRelativeAngularChange(child.mem,parent.mem,want);
		V3 actual=Load3(child.mem,hk::kAngVelocity)-Load3(parent.mem,hk::kAngVelocity);
		Check(ok && Len(actual-want)<1e-4f,"couple : variation relative demandee",Len(actual-want));
		V3 wc=ToLocal(child.mem,Load3(child.mem,hk::kAngVelocity));
		V3 pc=ToWorld(child.mem,{wc.x/0.5f,wc.y/0.2f,wc.z/0.1f});
		V3 pp=Load3(parent.mem,hk::kAngVelocity)*5.f;
		Check(Len(pc+pp)<1e-4f,"couple : moment angulaire conserve",Len(pc+pp));
	}

	// 15. la cible de la main est accessible et se trouve avant la surface.
	{
		V3 target={};
		Check(BraceTarget({0,0,0},{0.8f,0,0},1.f,target) && fabsf(target.x-0.74f)<1e-4f,"appui : main avant surface",target.x);
		Check(!BraceTarget({0,0,0},{1.2f,0,0},1.f,target),"appui : surface hors portee",0.f);
	}

	// 16. zone d'appui : un pied en l'air ne masque pas un desequilibre.
	{
		V3 feet[2]={{0,0,0},{6,0,1}}, cp={5,0,0}, closest={};
		bool ground[2]={true,false};
		Check(fabsf(SupportDistance(cp,feet,ground,closest)-5.f)<1e-4f,"appui : pied en l'air ignore",closest.x);
		Check(SwingFoot(cp,feet,ground)==1,"pas : ne leve pas le seul pied d'appui",float(SwingFoot(cp,feet,ground)));
		ground[0]=false;
		Check(SwingFoot(cp,feet,ground)==-1,"pas : aucun appui",float(SwingFoot(cp,feet,ground)));
	}
	// 17. restaurer les valeurs natives sans ecraser les autres mods.
	{
		SettingOverride s;
		Check(s.Set(10,20)==20 && s.Restore(20)==10,"reglage : restauration de la valeur initiale",10.f);
		s.Set(10,20);
		Check(s.Restore(30)==30,"reglage : valeur externe preservee",30.f);
		s.Set(10,20); s.Set(30,40);
		Check(s.Restore(40)==30,"reglage : derniere valeur externe restauree",30.f);
	}
	// 18. signature de pose : la meme quantite d'os ne suffit pas.
	{
		Dummy d;
		UInt32 first=BodySignature(d.b,6);
		d.b[2].name="Other bone";
		Check(first!=BodySignature(d.b,6),"pose : changement du squelette detecte",1.f);
	}

	// 19. horloge PSI : aucun double traitement, nouveau monde et recul recalibrent.
	{
		PsiSample p={}; int w=0,w2=0;
		Check(p.Advance(&w,1.f)<0.f,"PSI : premier echantillon",-1.f);
		Check(p.Advance(&w,1.f)==0.f,"PSI : aucun sous-pas avance",0.f);
		Check(fabsf(p.Advance(&w,1.02f)-0.02f)<1e-5f,"PSI : avance de simulation",0.02f);
		Check(p.Advance(&w,0.1f)<0.f,"PSI : recul/recalage",-1.f);
		Check(p.Advance(&w2,1.f)<0.f,"PSI : changement de monde",-1.f);
		Check(p.Advance(&w2,1.1f)<0.f,"PSI : intervalle trop long recalibre",-1.f);
	}
	// 20. accroche souple : force limitee, casse en cas d'etirement ou de surcharge.
	{
		V3 J={};
		bool ok=GripImpulse({0.01f,0,0},{0,0,0},1.f,2.f,9.8f,dt,J);
		Check(ok && J.x>0 && Len(J)<=2.f*9.8f*3.f*dt+1e-5f,"accroche : attraction bornee",Len(J));
		Check(!GripImpulse({0.3f,0,0},{0,0,0},1.f,2.f,9.8f,dt,J),"accroche : casse par extension",0.f);
		Check(!GripImpulse({0,0,0},{100.f,0,0},1.f,2.f,9.8f,dt,J),"accroche : casse par surcharge",0.f);
	}
	// 21. relever : attendre l'arret, preparer les appuis, rendre la main une fois redresse.
	{
		Check(ChooseRecovery(1.f,0.f,8.f,10.f,T0,false,false)==RecoveryStage::Wait,"relever : attend la fin de chute",0.f);
		Check(ChooseRecovery(2.f,0.f,0.f,10.f,T0,false,true)==RecoveryStage::Tuck,"relever : sur le dos",1.f);
		Check(ChooseRecovery(2.f,0.f,0.f,10.f,T0,false,false)==RecoveryStage::Brace,"relever : cherche appui",2.f);
		Check(ChooseRecovery(5.f,0.5f,0.f,10.f,T0,true,false)==RecoveryStage::Raise,"relever : aide avec appui",3.f);
		Check(ChooseRecovery(8.f,0.8f,0.f,10.f,T0,true,false)==RecoveryStage::Handoff,"relever : rend la main",4.f);
	}

	// 22. feedback partiel : ne modifie pas un parent anime, meme si l'enfant est dynamique.
	{
		Dummy d;
		d.m.hasPose=true; d.m.poseCount=6; d.m.poseSignature=BodySignature(d.b,6);
		for(int k=0;k<6;++k) d.m.pose[k]=RotOf(d.body[k].mem);
		for(int k=0;k<6;++k) At<UInt8>(d.body[k].mem,hk::kMotionType)=hk::kKeyframed;
		At<UInt8>(d.body[1].mem,hk::kMotionType)=hk::kBox;
		SetRot(d.body[1],AxisAngle({0,0,1},0.5f));
		int done=UpdatePartialFeedback(d.m,d.b,6,dt);
		Check(done==1 && Len(Load3(d.body[1].mem,hk::kAngVelocity))>0.f,"feedback : membre dynamique pilote",float(done));
		Check(Len(Load3(d.body[0].mem,hk::kAngVelocity))==0.f,"feedback : parent anime inchange",0.f);
	}

	// 23. INI et impulsions invalides : pas de contamination numerique.
	{
		Check(ParseFiniteNumber("nan",2.f)==2.f,"INI : NaN refuse",2.f);
		Check(ParseFiniteNumber("inf",2.f)==2.f,"INI : infini refuse",2.f);
		Check(ParseFiniteNumber("1.2abc",2.f)==2.f,"INI : suffixe invalide refuse",2.f);
		Check(ParseFiniteNumber(" 1.25 ",2.f)==1.25f,"INI : valeur valide",1.25f);
		FakeBody f; InitBody(f,{0,0,0},2.f,2.f);
		V3 bad={nanf(""),0,0};
		Check(!ApplyImpulse(f.mem,bad,{0,0,0}),"impulsion : NaN refuse",0.f);
		AddLinVel(f.mem,bad);
		Check(Finite(Load3(f.mem,hk::kLinVelocity)),"vitesse : NaN ignore",0.f);
	}
	// 24. contrainte virtuelle : vitesse relative corrigee, moment lineaire ET angulaire conserves.
	{
		FakeBody hand,object;
		InitBody(hand,{0,0,0},2.f,2.f); InitBody(object,{0,1,0},4.f,4.f);
		V3 p={0,0.5f,0},J={};
		bool ok=SolvePointGrip(hand.mem,object.mem,p,{0.05f,0,0},1.f,dt,J);
		Check(ok&&J.x>0.f&&Len(J)<=2.f*9.8f*3.f*dt+1e-5f,"accroche effective : impulsion bornee",Len(J));
		ApplyImpulse(hand.mem,J,p); ApplyImpulse(object.mem,J*-1.f,p);
		V3 ph=Load3(hand.mem,hk::kLinVelocity)*2.f,po=Load3(object.mem,hk::kLinVelocity)*4.f;
		V3 angular=Load3(hand.mem,hk::kAngVelocity)*2.f+Load3(object.mem,hk::kAngVelocity)*4.f+Cross(BodyCenter(object.mem),po);
		Check(Len(ph+po)<1e-5f,"accroche effective : moment lineaire conserve",Len(ph+po));
		Check(Len(angular)<1e-5f,"accroche effective : moment angulaire conserve",Len(angular));
		Check(PointVelocity(hand.mem,p).x>PointVelocity(object.mem,p).x,"accroche effective : point rapproche",PointVelocity(hand.mem,p).x);
	}

	// 25. morphologie : les extremites portantes, pas la tete ou la queue.
	{
		Body creature[8]={{"Body",nullptr,-1},{"Leg Front L",nullptr,0},{"Paw Front L",nullptr,1},{"Leg Front R",nullptr,0},{"Paw Front R",nullptr,3},{"Tail",nullptr,0},{"Head",nullptr,0},{"Wing",nullptr,0}};
		int feet[16]={};
		int count=SupportLimbs(creature,8,0,feet,16);
		Check(count==2&&feet[0]==2&&feet[1]==4,"morphologie : extremites distales seules",float(count));
		Check(!SupportLimbName("Tail claw")&&SupportLimbName("Left hind FOOT"),"morphologie : filtre des noms",1.f);
	}
	// 26. polygone d'appui : interieur, exterieur, points dupliques et segment.
	{
		V3 corners[5]={{-1,-1,0},{1,1,0},{-1,1,0},{1,-1,0},{-1,-1,1}},q={};
		Check(FootprintDistance({0,0,0},corners,5,q)<1e-5f,"polygone : centre stable",0.f);
		Check(fabsf(FootprintDistance({3,0,0},corners,5,q)-2.f)<1e-5f&&fabsf(q.x-1.f)<1e-5f,"polygone : distance exterieure",q.x);
		V3 segment[3]={{-1,0,0},{1,0,0},{1,0,0}};
		Check(fabsf(FootprintDistance({0,2,0},segment,3,q)-2.f)<1e-5f,"polygone : deux appuis",2.f);
	}

	// 27. relever : mouvement du tronc borne, vers l'appui reel.
	{
		V3 goal=RecoveryGoal({0,0,1},{5,0,0},0.f,10.f,0.68f);
		Check(fabsf(goal.x-1.8f)<1e-4f&&fabsf(goal.z-6.8f)<1e-4f,"relever : cible verticale et translation bornees",goal.x);
		goal=RecoveryGoal({0,0,1},{0.5f,0,0},0.f,10.f,0.68f);
		Check(fabsf(goal.x-0.5f)<1e-4f,"relever : appui proche sans depassement",goal.x);
	}

	// 28. variation des morts : le choc et la zone changent le comportement dans les bornes.
	{
		DeathMotion soft=ChooseDeathMotion(HitRegion::Torso,0.f,0.7f),hard=ChooseDeathMotion(HitRegion::Torso,1.f,0.7f);
		DeathMotion leg=ChooseDeathMotion(HitRegion::Leg,0.f,0.7f);
		Check(hard.timeBias<soft.timeBias&&hard.hold<soft.hold,"mort : choc violent raccourcit le maintien",hard.timeBias);
		Check(leg.hold<soft.hold&&leg.tempo>soft.tempo,"mort : jambe touchee, appui plus fragile",leg.hold);
		Check(ChooseDeathMotion(HitRegion::Head,1.f,0.f).timeBias>=0.f,"mort : borne basse",0.f);
		V3 shoulder={0,1,1},chest={0,0,1};
		V3 target=ProtectiveTarget(shoulder,chest,{1,0,0},{-2,0,-1},1.f);
		Check(target.x<0.f&&target.z<shoulder.z&&Len(target-shoulder)<=1.f,"protection : direction de chute et portee",target.x);
	}
	// 29. transition : torse dynamique obligatoire, snapshot independant du squelette courant.
	{
		Dummy d;
		Check(!DeathPhysicsReady(d.b,6,false),"mort : attendre confirmation du moteur",0.f);
		At<UInt8>(d.body[1].mem,hk::kMotionType)=hk::kKeyframed;
		Check(!DeathPhysicsReady(d.b,6,true),"mort : torse encore anime",0.f);
		At<UInt8>(d.body[1].mem,hk::kMotionType)=hk::kBox;
		Check(DeathPhysicsReady(d.b,6,true),"mort : ragdoll pret",1.f);
		MuscleTask dest={}; d.m.hasPose=true; d.m.standingPose=true; d.m.poseCount=6; d.m.poseSignature=BodySignature(d.b,6);
		Check(CopyCapturedPose(dest,d.m)&&dest.h0==d.m.h0&&dest.poseSignature==d.m.poseSignature,"mort : snapshot de pose conserve",dest.h0);
	}
	// 30. ne pas doubler l'elan deja transmis ; la somme des impulsions ne depend pas du nombre d'os.
	{
		Check(Len(MissingCarry({3,0,0},{3,0,0}))<1e-5f,"elan : deja transmis",0.f);
		Check(fabsf(MissingCarry({3,0,0},{1,0,0}).x-2.f)<1e-5f,"elan : seulement la part manquante",2.f);
		Dummy d; V3 impulse={12,0,0},p=BodyCenter(d.body[0].mem);
		int done=PushBodyAndNeighbours(d.b,6,0,impulse,p);
		V3 sum={};
		for(int k=0;k<6;++k) sum=sum+Load3(d.body[k].mem,hk::kLinVelocity)*MassOf(d.body[k].mem);
		Check(done>1&&Len(sum-impulse)<1e-4f,"impact : somme des impulsions conservee",sum.x);
	}

	// 31. sol : un corps en chute libre, debout, ou en rotation rapide ne passe pas au sol.
	{
		FloorPhase floor={};
		bool stable=false;
		for(int i=0;i<30;++i)
			stable=floor.Observe(0.01f,10.f,9.8f,1.f,0.5f,0.f,0.5f-9.8f*i*0.01f,false,false);
		Check(!stable,"sol : acceleration de chute libre refusee",floor.quiet);
		floor=FloorPhase{};
		for(int i=0;i<30;++i) stable=floor.Observe(0.01f,10.f,9.8f,8.f,0.f,0.f,0.f,false,false);
		Check(!stable,"sol : pose haute refusee",floor.quiet);
		floor=FloorPhase{};
		for(int i=0;i<30;++i) stable=floor.Observe(0.01f,10.f,9.8f,1.f,0.f,8.f,0.f,false,false);
		Check(!stable,"sol : rotation rapide refusee",floor.quiet);
		floor=FloorPhase{};
		for(int i=0;i<30;++i) stable=floor.Observe(0.01f,10.f,9.8f,1.f,0.f,0.f,0.f,false,false);
		Check(stable,"sol : immobilite basse prolongee",floor.quiet);
		Check(floor.Observe(0.01f,10.f,9.8f,2.f,3.8f,2.f,0.f,false,false),"sol : gestes moderes ne coupent pas la phase",floor.quiet);
		Check(!floor.Observe(0.01f,10.f,9.8f,1.f,7.f,0.f,-7.f,false,false),"sol : sortie lors d'une nouvelle chute",floor.quiet);
		floor=FloorPhase{};
		for(int i=0;i<30;++i) stable=floor.Observe(0.01f,10.f,9.8f,1.f,0.f,0.f,0.f,false,true);
		Check(!stable,"sol : terrain exige un contact",floor.quiet);
		for(int i=0;i<30;++i) stable=floor.Observe(0.01f,10.f,9.8f,1.f,0.f,0.f,0.f,true,true);
		Check(stable,"sol : contact confirme",floor.quiet);
		Check(ExtendFall(2.f,0.f,1.5f)&&!ExtendFall(3.1f,0.f,1.5f),"sol : attente bornee",3.f);
		Check(fabsf(CurlRadius(10.f,0.6f)-6.f)<1e-5f,"sol : cible anatomique constante",6.f);
	}
	// 32. longueurs du squelette independantes de la pose debout.
	{
		Dummy d; CaptureLimbLengths(d.m,d.b,6);
		Check(d.m.bodyScale>0.f&&d.m.legRest[0]>0.f&&d.m.legRest[1]>0.f,"morphologie : longueurs mesurees",d.m.bodyScale);
		MuscleTask dst={}; CopyCapturedPose(dst,d.m);
		Check(dst.bodyScale==d.m.bodyScale&&dst.legRest[0]==d.m.legRest[0],"morphologie : longueurs conservees",dst.bodyScale);
	}

	// 33. un muscle ne doit pas ecrire dans un corps anime, meme si le membre est dynamique.
	{
		Dummy d; At<UInt8>(d.body[0].mem,hk::kMotionType)=hk::kKeyframed;
		PullBody(d.b,1,0,{1,0,14},30.f,5.f,4.f,1.f,dt);
		Check(Len(Load3(d.body[0].mem,hk::kLinVelocity))==0.f&&Len(Load3(d.body[1].mem,hk::kLinVelocity))==0.f,"muscle : refuse un appui anime",0.f);
	}

	// 34. reflexes directionnels : avant, arriere, lateral, chute verticale et portee.
	{
		FallFrame frame=MakeFallFrame({0,0,0},{0,0,1},{-0.5f,0,1},{0.5f,0,1},{0,1,0});
		Check(frame.valid&&frame.forward.y>0.99f&&frame.right.x>0.99f,"reflexe : repere anatomique",frame.forward.y);
		V3 sh={0.5f,0,1},head={0,0,1.5f};
		V3 front=DirectionalGuard(sh,head,frame,{0,1,0},1,1.f,0.f);
		V3 back=DirectionalGuard(sh,head,frame,{0,-1,0},1,1.f,0.f);
		Check(front.y>0.4f&&front.z<sh.z,"reflexe : chute avant, bras vers le sol",front.y);
		Check(back.z>front.z&&Len(back-head)<Len(front-head),"reflexe : chute arriere, protection tete",back.z);
		V3 nearGuard=DirectionalGuard(sh,head,frame,{1,0,0},1,1.f,0.f);
		V3 farGuard=DirectionalGuard(sh,head,frame,{-1,0,0},1,1.f,0.f);
		Check(nearGuard.x>farGuard.x&&nearGuard.z<farGuard.z,"reflexe : lateral, bras proche different",nearGuard.x);
		Check(Len(nearGuard-sh)<=0.951f&&Len(back-sh)<=0.951f,"reflexe : portee bornee",Len(nearGuard-sh));
		Check(Len(FallDirection({0,0,-5},{0,0,0},{1,0,0},10.f))==0.f,"reflexe : chute verticale",0.f);
		V3 goal={1,0,0},initial={0,0,0};
		V3 a=SmoothGuard(initial,goal,0.02f,0.f),b=SmoothGuard(SmoothGuard(initial,goal,0.01f,0.f),goal,0.01f,0.f);
		Check(Len(a-b)<1e-5f&&a.x>0.f&&a.x<1.f,"reflexe : transition exponentielle",a.x);
	}
	// 35. inference de choc : pas de reflexe en chute libre, mais deceleration nette.
	{
		FallReflex r={};
		r.Observe({4,0,0},10.f,{0,0,-9.8f},1.f,0.02f,true);
		r.Observe({4,0,-0.196f},10.f,{0,0,-9.8f},1.f,0.02f,true);
		Check(r.pulse==0.f,"choc : gravite seule ignoree",r.pulse);
		r.Observe({-1,0,-0.392f},10.f,{0,0,-9.8f},1.f,0.02f,true);
		Check(r.pulse>0.f&&r.approach.x>0.9f,"choc : rebond redirige la protection",r.pulse);
		float before=r.pulse;
		r.Observe({-1,0,-0.588f},10.f,{0,0,-9.8f},1.f,0.02f,true);
		Check(r.pulse<before,"choc : reflexe decroissant",r.pulse);
		r.Observe({-1,0,0},10.f,{0,0,-9.8f},1.f,0.02f,false);
		Check(r.pulse==0.f,"choc : pas de reflexe debout",0.f);
		r=FallReflex{};
		r.Observe({4,0,0},10.f,{0,0,-9.8f},1.f,0.02f,true);
		r.Observe({-1,0,0},20.f,{0,0,-9.8f},1.f,0.02f,true);
		Check(r.pulse==0.f,"choc : changement de masse ignore",0.f);
	}
	// 36. coude/genou : longueur des deux segments et cote de flexion preserves.
	{
		V3 target={};
		bool ok=BendTarget({0,0,0},{0.5f,0.86f,0},{1,0,0},{0,1,0},1.f,1.f,target);
		Check(ok&&fabsf(Len(target)-1.f)<1e-4f&&fabsf(Len(target-V3{1,0,0})-1.f)<1e-4f,"membre : deux longueurs respectees",target.y);
		ok=BendTarget({0,0,0},{0.5f,-0.86f,0},{1,0,0},{0,1,0},1.f,1.f,target);
		Check(ok&&target.y<0.f,"membre : pas de retournement brutal",target.y);
		Check(!BendTarget({0,0,0},{1,0,0},{4,0,0},{0,1,0},1.f,1.f,target),"membre : extension impossible refusee",0.f);
		Dummy d; V3 v; float mass;
		AddLinVel(d.body[0].mem,{2,0,0});
		bool sampled=CenterVelocity(d.b,6,v,mass);
		Check(sampled&&fabsf(v.x*mass-30.f)<1e-4f,"choc : vitesse ponderee par masse",v.x);
	}

	// 37. projection globale : conservation P/L, y compris les termes orbitaux,
	// sans effacer l'impulsion initiale de l'impact.
	{
		FakeBody f[3]; Body b[3];
		InitBody(f[0],{0,0,0},2.f,3.f);InitBody(f[1],{1,2,0},4.f,5.f);InitBody(f[2],{-1,0,1},6.f,7.f);
		SetRot(f[0],AxisAngle({1,2,3},0.7f)); At<float>(f[0].mem,hk::kInvInertia+4)=0.2f;
		for(int i=0;i<3;++i) {b[i]={"body",f[i].mem,i-1};AddLinVel(f[i].mem,{3,2,-1});AddAngVel(f[i].mem,{0.1f,0.2f,0.3f});}
		InternalMotion batch={}; bool touched[kMaxBodies]={};
		Check(batch.Capture(b,3),"projection : capture corps dynamiques",1.f);
		AddLinVel(f[0].mem,{1,0,0});AddLinVel(f[1].mem,{-0.5f,0,0});AddAngVel(f[2].mem,{0,0,1});
		bool ok=batch.Project(b,nullptr,100.f,100.f,touched);
		V3 p={},l={};
		for(int i=0;i<3;++i)
		{
			const auto& e=batch.before[i];
			V3 dp=(Load3(f[i].mem,hk::kLinVelocity)-e.v)*e.mass;
			p=p+dp;l=l+batch.Spin(e,Load3(f[i].mem,hk::kAngVelocity)-e.w)+Cross(e.pos-batch.origin,dp);
		}
		Check(ok&&Len(p)<1e-4f,"projection : quantite de mouvement initiale conservee",Len(p));
		Check(Len(l)<1e-4f,"projection : moment angulaire total conserve",Len(l));
		Check(Len(Load3(f[0].mem,hk::kLinVelocity)-batch.before[0].v)>0.01f,"projection : mouvement relatif conserve",Len(Load3(f[0].mem,hk::kLinVelocity)-batch.before[0].v));
	}
	// 38. correction par appui et plafond commun, y compris un corps anime.
	{
		Dummy d; InternalMotion batch={}; bool touched[kMaxBodies]={},support[kMaxBodies]={};
		support[2]=support[4]=true;
		Check(batch.Capture(d.b,6),"projection appui : capture",1.f);
		AddAngVel(d.body[0].mem,{0,8,0});AddLinVel(d.body[1].mem,{3,0,0});
		bool ok=batch.Project(d.b,support,0.5f,0.5f,touched);
		V3 p={},l={};float peakV=0.f,peakW=0.f;
		for(int i=0;i<6;++i)
		{
			const auto& e=batch.before[i]; V3 dv=Load3(d.body[i].mem,hk::kLinVelocity)-e.v,dw=Load3(d.body[i].mem,hk::kAngVelocity)-e.w;
			V3 dp=dv*e.mass; p=p+dp;l=l+batch.Spin(e,dw)+Cross(e.pos-batch.origin,dp);
			peakV=fmaxf(peakV,Len(dv));peakW=fmaxf(peakW,Len(dw));
		}
		Check(ok&&Len(p)<1e-4f&&Len(l)<1e-3f,"projection appui : conservation sous plafond",Len(l));
		Check(peakV<=0.50001f&&peakW<=0.50001f,"projection appui : limites communes",fmaxf(peakV,peakW));
		Check(Len(Load3(d.body[3].mem,hk::kAngVelocity))==0.f&&Len(Load3(d.body[3].mem,hk::kLinVelocity))==0.f,"projection appui : autre jambe inchangee",0.f);
		At<UInt8>(d.body[5].mem,hk::kMotionType)=hk::kKeyframed;
		Check(!batch.Capture(d.b,6),"projection : refuse systeme avec animation",0.f);
	}
	// 39. partage de force continu et independant du framerate.
	{
		float a=BlendBehavior(0.f,1.f,0.02f,10.f),b=BlendBehavior(BlendBehavior(0.f,1.f,0.01f,10.f),1.f,0.01f,10.f);
		Check(a>0.f&&a<1.f&&fabsf(a-b)<1e-6f,"transition : lissage independant du pas",a);
		Check(BlendBehavior(a,0.f,0.02f,10.f)<a,"transition : relachement progressif",a);
	}

	// 40. l'appui retenu pour la correction est l'appui lu avant les impulsions.
	{
		Dummy d; bool touched[kMaxBodies]={}; const char* why="";
		bool ok=BalanceHumanoid(d.m,d.b,6,1,0,0.f,dt,1.f,1000,touched,why);
		Check(ok&&d.m.balanceGrounded[0]&&d.m.balanceGrounded[1],"appui : instantane avant les impulsions",1.f);
	}

	// 41. transfert de charge, pas d'appui fictif et dechargement de la jambe blessee.
	{
		V3 feet[2]={{-1,0,0},{1,0,0}};bool grounded[2]={true,true};
		float cap[2]={1.f,1.f},load[2]={};
		LoadDistribution({0,0,3},feet,grounded,cap,dt,1.f,load);
		Check(fabsf(load[0]-0.5f)<1e-5f&&fabsf(load[0]+load[1]-1.f)<1e-5f,"charge : repartition symetrique",load[0]);
		LoadDistribution({1,0,3},feet,grounded,cap,dt,1.f,load);
		Check(load[1]>0.5f&&load[1]<0.8f,"charge : transfert progressif vers le centre de masse",load[1]);
		cap[1]=0.15f;for(int i=0;i<120;++i) LoadDistribution({0,0,3},feet,grounded,cap,dt,1.f,load);
		Check(load[0]>0.8f,"charge : decharge de la jambe faible",load[0]);
		grounded[0]=false;LoadDistribution({0,0,3},feet,grounded,cap,dt,1.f,load);
		Check(load[0]==0.f&&load[1]==1.f,"charge : appui perdu retire immediatement",load[0]);
		grounded[1]=false;LoadDistribution({0,0,3},feet,grounded,cap,dt,1.f,load);
		Check(load[0]+load[1]==0.f,"charge : aucun pied au sol",0.f);
	}
	// 42. pas lateral, choix de l'appui et pas croise borne.
	{
		V3 feet[2]={{-1,0,0},{1,0,0}},right={1,0,0};bool grounded[2]={true,true};
		float cap[2]={1.f,1.f},load[2]={0.5f,0.5f};
		Check(AdaptiveSwingFoot({5,0,0},feet,grounded,cap,load,right,10.f)==1,"pas adaptatif : jambe du cote du desequilibre",1.f);
		cap[0]=0.05f;
		Check(AdaptiveSwingFoot({5,0,0},feet,grounded,cap,load,right,10.f)==-1,"pas adaptatif : aucun appui et balancement suffisants",0.f);
		cap[0]=0.2f;cap[1]=1.f;load[0]=0.1f;load[1]=0.9f;
		Check(AdaptiveSwingFoot({0,6,0},feet,grounded,cap,load,right,10.f)==0,"pas adaptatif : garde la jambe forte en appui",0.f);
		grounded[0]=false;
		Check(AdaptiveSwingFoot({0,5,0},feet,grounded,cap,load,right,10.f)==0,"pas adaptatif : ne leve pas le seul appui",0.f);
		V3 arc;
		V3 a=AdaptiveLanding({-4,2,0},feet[1],right,{-1,0,0},0,10.f,2.f,1.f,arc);
		Check(a.x<feet[1].x&&Len(arc)<1e-5f,"pas adaptatif : separation normale",a.x);
		V3 cross=AdaptiveLanding({6,0,0},feet[1],right,{1,0,0},0,10.f,2.f,1.f,arc);
		Check(cross.x>feet[1].x&&cross.x-feet[1].x<=2.5001f&&Len(arc)>0.f,"pas adaptatif : croisement limite et arc",cross.x);
		V3 uncross=AdaptiveLanding({6,0,0},feet[1],right,{1,0,0},0,10.f,2.f,1.f,arc,false);
		Check(uncross.x<feet[1].x&&Len(arc)<1e-5f,"pas adaptatif : croisement interdit en mode terrain",uncross.x);
		V3 farTarget=AdaptiveLanding({0,100,0},feet[0],right,{0,1,0},1,10.f,2.f,1.f,arc);
		Check(Len(farTarget-feet[0])<=9.0001f,"pas adaptatif : longueur bornee",Len(farTarget-feet[0]));
	}
	// 43. fatigue : accumulation locale, monotone et relative au temps naturel.
	{
		float a=AccumulateFatigue(0.f,0.8f,0.04f,1.f);
		float b=AccumulateFatigue(AccumulateFatigue(0.f,0.8f,0.02f,1.f),0.8f,0.02f,1.f);
		Check(a>0.f&&fabsf(a-b)<1e-6f,"fatigue : accumulation independante du pas",a);
		Check(AccumulateFatigue(0.9f,1.f,10.f,1.f)==1.f&&FatigueAvailability(1.f)>0.39f,"fatigue : bornes",FatigueAvailability(1.f));
		Dummy d;AddAngVel(d.body[2].mem,{0,0,8});
		UpdateFatigue(d.m,d.b,6,dt,T0);
		Check(d.m.jointFatigue[2]>d.m.jointFatigue[3]&&d.m.legFatigue[0]>d.m.legFatigue[1],"fatigue : articulation sollicitee plus faible",d.m.legFatigue[0]);
		Check(LegCapacity(d.m,0)<LegCapacity(d.m,1),"fatigue : transfert vers la jambe moins sollicitee",LegCapacity(d.m,0));
	}
	// 44. integration de la logique adaptative de charge/pas dans le mannequin.
	{
		Dummy d;d.m.dying=true;d.m.legPower[0]=0.3f;
		bool touched[kMaxBodies]={};const char* why="";
		bool ok=BalanceHumanoid(d.m,d.b,6,1,0,0.f,dt,1.f,1000,touched,why);
		V3 p={};for(int k=0;k<6;++k)p=p+Load3(d.body[k].mem,hk::kLinVelocity)*MassOf(d.body[k].mem);
		Check(ok&&d.m.loadShare[1]>d.m.loadShare[0],"equilibre adaptatif : jambe saine porte davantage",d.m.loadShare[1]);
		Check(Len(p)<1e-3f,"equilibre adaptatif : impulsion lineaire conservee",Len(p));
		Dummy healthy;healthy.m.dying=true;healthy.m.death.motion=DeathMotion{};
		bool stays=true;for(int i=0;i<120&&stays;++i) stays=healthy.Step(i*dt,dt,1.f,why);
		Check(stays&&healthy.m.steps==0&&fabsf(healthy.Height()-10.f)<0.35f,"equilibre adaptatif : maintien symetrique sans pas",healthy.Height());
	}

	// 45. posture initiale : accepter la course, refuser les poses basses / couchees / en vol.
	{
		Check(StandingGeometry(9.f,9.f,10.f,10.f,1.f),"posture : debout",1.f);
		Check(StandingGeometry(5.f,9.f,10.f,10.f,0.9f),"posture : une jambe etendue",1.f);
		Check(!StandingGeometry(5.f,6.f,10.f,10.f,1.f),"posture : bassin bas",0.f);
		Check(!StandingGeometry(9.f,9.f,10.f,10.f,0.3f),"posture : tronc couche",0.f);
		Check(!StandingGeometry(9.f,9.f,0.f,10.f,1.f),"posture : longueur invalide",0.f);
		Check(AirborneAtImpact(-7.f,10.f,9.8f)&&!AirborneAtImpact(1.f,10.f,9.8f),"posture : vitesse verticale distinguee",1.f);
	}
	// 46. impacts successifs : severite, perte de force locale et aucune prolongation.
	{
		float weak=HitRemaining(2.f,0.4f,0.f,true),strong=HitRemaining(2.f,0.4f,1.f,true);
		Check(strong<weak&&weak<2.f,"impact : severite module le maintien",strong);
		Check(HitRemaining(0.02f,1.f,1.f,true)<=0.02f&&HitRemaining(0.f,1.f,1.f,true)==0.f,"impact : jamais rallonger",0.f);
		float a=HitLimbPower(1.f,0.3f,0.f,true),b=HitLimbPower(1.f,0.3f,1.f,true);
		Check(a>b&&a<1.f&&HitLimbPower(b,0.3f,1.f,true)<b,"impact : affaiblissement local cumulatif",b);
		Check(fabsf(HitLimbPower(1.f,0.3f,0.f,false)-0.3f)<1e-5f,"impact : mode historique conserve",0.3f);
	}
	// 47. cause de mort : candidats recents et confirmes, jamais un ancien coup non fatal.
	{
		Check(FreshDeathCandidate(false,199)&&FreshDeathCandidate(false,200),"mort : candidat recent",1.f);
		Check(!FreshDeathCandidate(false,201)&&!FreshDeathCandidate(false,1000),"mort : candidat perime",0.f);
		Check(FreshDeathCandidate(true,1000),"mort : impact confirme garde pendant attente physique",1.f);
	}

	// 48. gestes au sol : repos, asymetrie, extinction, limites et posture.
	{
		FloorDrive a=GroundDrive(0.37f,3.f,1.f,0.f,0,0.6f),b=GroundDrive(0.37f,3.f,1.f,0.f,1,0.6f);
		Check(a.effort>0.85f&&b.effort==0.f,"sol adaptatif : alternance des membres",a.effort);
		Check(GroundDrive(0.74f,3.f,1.f,0.f,0,0.6f).effort<1e-5f,"sol adaptatif : transition sans effort",0.f);
		Check(GroundDrive(3.f,3.f,1.f,0.f,0,0.6f).effort==0.f,"sol adaptatif : extinction finale",0.f);
		Check(a.curl>=0.25f&&a.curl<0.6f,"sol adaptatif : repli borne",a.curl);
		V3 sh={0.4f,0,0.3f},chest={0,0,0.3f},pel={0,-1,0.3f};
		V3 prone=GroundHandTarget(sh,chest,pel,{0,0,-1},1.f,a),supine=GroundHandTarget(sh,chest,pel,{0,0,1},1.f,a);
		Check(prone.z>=sh.z-0.081f&&Len(prone-sh)<=0.951f,"sol adaptatif : main non dirigee sous le tronc",prone.z);
		Check(supine.z>prone.z&&Len(supine-sh)<=0.951f,"sol adaptatif : posture change la cible",supine.z);
	}
	// 49. le plafond naturel des petits membres est plus faible sans depasser le MCM.
	{
		float a=LimbSpeedLimit(4.f,0.1f,9.8f),b=LimbSpeedLimit(4.f,1.f,9.8f);
		Check(a>0.f&&a<b&&b<=4.f,"morphologie : limite selon la longueur",a);
		Check(LimbSpeedLimit(0.f,1.f,9.8f)==0.f&&LimbSpeedLimit(1.f,10.f,9.8f)==1.f,"morphologie : plafond utilisateur",1.f);
		Check(LimbSpeedLimit(4.f,0.f,9.8f)==4.f,"morphologie : repli pour longueur inconnue",4.f);
		FakeBody f[2];InitBody(f[0],{0,0,0},2.f,2.f);InitBody(f[1],{0,1,0},6.f,6.f);
		Body bodies[2]={{"Hand",f[0].mem,1},{"Chest",f[1].mem,-1}};
		PullAdaptiveLimb(bodies,0,1,{100,0,0},1.f,dt,0.1f);
		V3 va=Load3(f[0].mem,hk::kLinVelocity),vb=Load3(f[1].mem,hk::kLinVelocity);
		Check(Len(va-vb)<=a+1e-5f&&Len(va*2.f+vb*6.f)<1e-5f,"morphologie : traction bornee et conservative",Len(va-vb));
	}

	// 50. morphologie : les doigts d'une meme patte et les griffes de bras ne multiplient pas les appuis.
	{
		Body creature[10]={{"Body",nullptr,-1},{"Leg L",nullptr,0},{"Paw L",nullptr,1},{"Toe 1",nullptr,2},{"Toe 2",nullptr,2},
			{"Leg R",nullptr,0},{"Paw R",nullptr,5},{"Arm R",nullptr,0},{"Claw",nullptr,7},{"Wing",nullptr,0}};
		int feet[16]={};
		int n=SupportLimbs(creature,10,0,feet,16);
		Check(n==2&&feet[0]==2&&feet[1]==6,"creature : une patte par branche, pas de griffe de bras",float(n));
	}
	// 51. estimation cinematique : stabilite, chute libre et patte levee.
	{
		FootObservation o={};bool ok=false;
		for(int i=0;i<6;++i) ok=o.Observe(0.f,0.f,5.f,5.f,9.8f,dt);
		Check(ok,"creature : appui estime apres stabilisation",o.quiet);
		Check(!o.Observe(0.f,2.f,5.f,5.f,9.8f,dt),"creature : patte levee refusee",o.quiet);
		o=FootObservation{};
		for(int i=0;i<6;++i) ok=o.Observe(-9.8f*i*dt,0.f,5.f,5.f,9.8f,dt);
		Check(!ok&&o.quiet==0.f,"creature : chute libre non prise pour un appui",o.quiet);
	}
	// 52. quadrupede simple : les efforts ont une reaction opposee et aucun appui ne pousse en vol.
	{
		FakeBody f[5]; Body bodies[5];
		InitBody(f[0],{0,0,5},20.f,12.f);bodies[0]={"Body",f[0].mem,-1};
		for(int k=1;k<5;++k)
		{
			InitBody(f[k],{(k&1)?-2.f:2.f,k<3?-2.f:2.f,0.f},3.f,2.f);
			bodies[k]={"Paw",f[k].mem,0};
		}
		MuscleTask m={};m.hasPose=true;m.poseCount=5;m.poseSignature=BodySignature(bodies,5);
		Check(CaptureCreatureProfile(m,bodies,5)&&m.creatureFeetCount==4,"creature : profil quadrupede",float(m.creatureFeetCount));
		bool touched[kMaxBodies]={},selected[kMaxBodies]={};bool ok=false;
		for(int j=0;j<5;++j) ok=CreatureContactSupport(m,bodies,5,0,1.f,dt,touched,false,selected);
		V3 p={};for(int k=0;k<5;++k)p=p+Load3(f[k].mem,hk::kLinVelocity)*MassOf(f[k].mem);
		Check(ok&&selected[1]&&selected[4]&&Load3(f[0].mem,hk::kLinVelocity).z>0.f,"creature : soutien sur les pattes",Load3(f[0].mem,hk::kLinVelocity).z);
		Check(Len(p)<1e-4f,"creature : impulsion lineaire opposee",Len(p));
		for(int k=0;k<5;++k)
		{
			float* v=&At<float>(f[k].mem,hk::kLinVelocity);v[0]=v[1]=0.f;v[2]=-10.f;
		}
		m.creatureProbeTime=0.2f;
		Check(!CreatureContactSupport(m,bodies,5,0,1.f,dt,touched,false),"creature : abandon en vol",0.f);
		Check(fabsf(Load3(f[0].mem,hk::kLinVelocity).z+10.f)<1e-5f,"creature : aucune annulation de la gravite",Load3(f[0].mem,hk::kLinVelocity).z);
	}

	// 53. rayons : un resultat inconnu ou un obstacle filtre n'est pas une trajectoire libre.
	{
		Check(ClassifyRayFraction(1.f,false)==RayState::Clear,"terrain : aucun impact signale",1.f);
		Check(ClassifyRayFraction(0.5f,false)==RayState::Obstacle,"terrain : impact sans objet identifiable bloque",0.f);
		Check(ClassifyRayFraction(0.5f,true)==RayState::Surface,"terrain : resultat a verifier",0.5f);
		Check(ClassifyRayFraction(-1.f,false)==RayState::Unavailable&&ClassifyRayFraction(1.f,true)==RayState::Unavailable,"terrain : resultat incoherent refuse",0.f);
	}
	// 54. planification complete avec faux rayons : premiere cible bloquee, alternative praticable.
	{
		Dummy d;V3 landing={};float lift=0.f;
		V3 other={0,0,0.5f},start={-2,0,0.5f},desired={6,0,0.5f};
		g_mockRay=[](V3 a,V3 b,V3& hit,UInt8**)->RayState
		{
			if(fabsf(a.x-b.x)+fabsf(a.y-b.y)<1e-5f) {hit={a.x,a.y,0.f};return RayState::Surface;}
			return b.x>5.f?RayState::Obstacle:RayState::Clear;
		};
		bool ok=PlanLanding(d.b,6,d.body[4].mem,other,start,desired,10.f,landing,lift);
		Check(ok&&landing.x<5.f&&landing.x>4.f&&lift>0.f,"terrain : pas alternatif si obstacle",landing.x);
		g_mockRay=[](V3 a,V3 b,V3& hit,UInt8**)->RayState
		{
			if(fabsf(a.x-b.x)+fabsf(a.y-b.y)<1e-5f) {hit={a.x,a.y,0.f};return RayState::Surface;}
			return RayState::Unavailable;
		};
		Check(!PlanLanding(d.b,6,d.body[4].mem,other,start,desired,10.f,landing,lift),"terrain : aucun pas si rayon indisponible",0.f);
		g_mockRay=[](V3 a,V3 b,V3& hit,UInt8**)->RayState
		{
			if(fabsf(a.x-b.x)+fabsf(a.y-b.y)<1e-5f) {hit={a.x,a.y,a.x>2.f?6.f:0.f};return RayState::Surface;}
			return RayState::Clear;
		};
		Check(!PlanLanding(d.b,6,d.body[4].mem,other,start,desired,10.f,landing,lift),"terrain : marche trop haute refusee",0.f);
		g_mockRay=nullptr;
		Check(!PlanLanding(d.b,6,d.body[4].mem,other,start,desired,10.f,landing,lift),"terrain : aucun monde de test",0.f);
	}

	// 55. Validation des deux corps avant une action/reaction.
	{
		FakeBody a,b;InitBody(a,{0,0,0},2.f,2.f);InitBody(b,{0,1,0},4.f,4.f);
		At<UInt8>(b.mem,hk::kMotionType)=hk::kKeyframed;
		Check(!ApplyRelativeAngularChange(a.mem,b.mem,{1,0,0})&&Len(Load3(a.mem,hk::kAngVelocity))==0.f,
			"couple : parent anime refuse",0.f);
		At<UInt8>(b.mem,hk::kMotionType)=hk::kBox;
		At<float>(b.mem,hk::kLinVelocity)=HUGE_VALF;
		Check(!AddVelocityPair(a.mem,b.mem,hk::kLinVelocity,{1,0,0},{-0.5f,0,0})&&Len(Load3(a.mem,hk::kLinVelocity))==0.f,
			"traction : aucune demi-impulsion invalide",0.f);
		At<float>(b.mem,hk::kLinVelocity)=0.f;
		Check(AddVelocityPair(a.mem,b.mem,hk::kLinVelocity,{1,0,0},{-0.5f,0,0})&&
			Len(Load3(a.mem,hk::kLinVelocity)*2.f+Load3(b.mem,hk::kLinVelocity)*4.f)<1e-6f,
			"traction : paire valide conserve P",0.f);
		Body pair[2]={{"A",a.mem,1},{"B",b.mem,-1}};
		PullBody(pair,0,1,{10,0,0},25.f,6.f,-1.f,1.f,dt);
		Check(Load3(a.mem,hk::kLinVelocity).x==1.f,"traction : limite negative refusee",1.f);
	}
	// 56. echantillon apres les efforts.
	{
		FloorPhase floor={};bool ok=false;
		for(int k=0;k<20;++k)
		{
			ok=floor.Observe(dt,10.f,9.8f,1.f,0.f,0.f,0.f,false,false);
			floor.RememberVelocity(0.f);
		}
		Check(ok,"sol : echantillon apres effort stable",floor.quiet);
		floor.RememberVelocity(-1.f);
		Check(floor.Observe(dt,10.f,9.8f,1.f,1.f,0.f,-1.f,false,false),"sol : propre impulsion ignoree",floor.quiet);
		floor.RememberVelocity(-1.f);
		for(int k=0;k<8;++k) ok=floor.Observe(dt,10.f,9.8f,1.f,1.f,0.f,-1.f-9.8f*dt*(k+1),false,false);
		Check(!ok,"sol : acceleration externe persistante detectee",floor.unstable);
	}
	// 57. projection inactive.
	{
		Dummy d;InternalMotion batch={};bool touched[kMaxBodies]={};
		bool ok=batch.Capture(d.b,6)&&batch.Project(d.b,nullptr,1.f,1.f,touched);
		bool any=false;for(int k=0;k<6;++k) any|=touched[k];
		Check(ok&&!any,"projection : aucun changement sans effort",0.f);
	}

	// 58. anticipation : deux segments, abandon en cas de requete incertaine.
	{
		Dummy d;V3 hit={};
		g_mockRay=[](V3 a,V3 b,V3& p,UInt8**)->RayState
		{
			if(a.x<0.2f) return RayState::Clear;
			p=(a+b)*0.5f;return RayState::Surface;
		};
		Check(PredictImpact(d.b,6,d.body[1].mem,{0,0,2},{4,0,0},{0,0,-9.8f},2.f,hit)&&hit.x>0.4f&&hit.z<2.f,
			"anticipation : obstacle sur second segment balistique",hit.x);
		g_mockRay=[](V3,V3,V3&,UInt8**)->RayState{return RayState::Unavailable;};
		Check(!PredictImpact(d.b,6,d.body[1].mem,{0,0,2},{4,0,0},{0,0,-9.8f},2.f,hit),"anticipation : inconnu refuse",0.f);
		g_mockRay=nullptr;
	}
	// 59. reception : pentes faibles, fortes et bords.
	{
		Dummy d; V3 p={0,0,0.5f};
		g_mockRay=[](V3 a,V3,V3& hit,UInt8**)->RayState{hit={a.x,a.y,0.4f*a.x+0.3f*a.y};return RayState::Surface;};
		Check(LandingPatch(d.b,6,d.body[4].mem,p,10.f,0.f),"terrain : pente moderee acceptee",1.f);
		g_mockRay=[](V3 a,V3,V3& hit,UInt8**)->RayState{hit={a.x,a.y,a.x};return RayState::Surface;};
		Check(!LandingPatch(d.b,6,d.body[4].mem,p,10.f,0.f),"terrain : pente trop forte refusee",0.f);
		g_mockRay=[](V3 a,V3,V3& hit,UInt8**)->RayState{if(a.x>0.5f)return RayState::Clear;hit={a.x,a.y,0.f};return RayState::Surface;};
		Check(!LandingPatch(d.b,6,d.body[4].mem,p,10.f,0.f),"terrain : bord sans appui refuse",0.f);
		g_mockRay=nullptr;
	}

	// 60. PD implicite : gain eleve, framerate et amortissement pur.
	{
		float worst=0.f;
		for(float step:{1.f/30.f,1.f/60.f,1.f/120.f,0.05f})
		{
			float x=0.f,v=0.f;
			bool finite=true;
			int count=int(2.f/step);
			for(int k=0;k<count;++k)
			{
				v+=ImplicitPD({1.f-x,0,0},{v,0,0},4000.f,120.f,1.f,step).x;
				x+=step*v;
				finite&=std::isfinite(x)&&std::isfinite(v)&&fabsf(x)<1.2f;
			}
			worst=fmaxf(worst,fabsf(1.f-x));
			Check(finite&&fabsf(1.f-x)<0.02f,"PD implicite : ressort raide stable",fabsf(1.f-x));
		}
		V3 damp=ImplicitPD({0,0,0},{5,0,0},0.f,300.f,1.f,0.05f);
		Check(damp.x<0.f&&damp.x> -5.f,"PD implicite : amortissement sans inversion",damp.x);
		Check(Len(ImplicitPD({1,0,0},{1,0,0},30.f,6.f,0.f,dt))==0.f,"PD implicite : force nulle",0.f);
		Check(Len(ImplicitPD({1,0,0},{1,0,0},-1.f,6.f,1.f,dt))==0.f,"PD implicite : gain invalide",0.f);
		V3 tiny=RotVec(AxisAngle({1,0,0},0.00001f));
		Check(fabsf(tiny.x-0.00001f)<1e-7f,"rotation : precision des petits angles",tiny.x);
	}

	// 61. tete et cou : limite relative au tronc et rotation repartie.
	{
		V3 forward={0,1,0},spine={0,0,1};
		V3 side=HeadAim(forward,spine,{1,0,0},1.f);
		Check(side.z< -0.5f&&Len(side)<=0.85f,"tete : regard lateral borne",Len(side));
		V3 back=HeadAim(forward,spine,{0,-1,0},1.f);
		Check(Len(back)<1e-5f,"tete : pas de regard force derriere le dos",Len(back));
		V3 tuck=HeadAim(forward,spine,forward-spine*0.28f,1.f);
		Check(tuck.x< -0.2f&&Len(tuck)<0.38f,"tete : flexion de protection",tuck.x);
		Check(Len(HeadAim(forward,spine,{1,0,0},0.f))==0.f,"tete : autorite nulle",0.f);
		V3 rotated=HeadAim({0,0,1},{0,-1,0},{1,0,0},1.f);
		Check(Len(rotated)>0.5f&&Len(rotated)<=0.85f,"tete : repere du tronc incline",Len(rotated));
		Check(fabsf(HeadShare(2,2,1)+HeadShare(1,2,1)-1.f)<1e-6f&&HeadShare(2,2,-1)==1.f&&HeadShare(0,2,1)==0.f,
			"tete : effort partage, aucun double comptage",1.f);
		FakeBody f[3];Body b[3];
		for(int i=0;i<3;++i) InitBody(f[i],{0,0,float(i)},2.f,2.f);
		b[0]={"Bip01 Spine2",f[0].mem,-1};b[1]={"Bip01 Neck",f[1].mem,0};b[2]={"Bip01 Head",f[2].mem,1};
		Check(NeckForHead(b,3,2,0)==1,"tete : cou dynamique reconnu",1.f);
		At<UInt8>(f[1].mem,hk::kMotionType)=hk::kKeyframed;
		Check(NeckForHead(b,3,2,0)==-1,"tete : cou anime exclu",0.f);
	}

	// 62. saisie : valider toutes les vitesses avant de modifier un des corps.
	{
		FakeBody a,b;InitBody(a,{0,0,0},2.f,2.f);InitBody(b,{0,1,0},4.f,4.f);
		V3 point={0,0.5f,0},j={0.25f,0,0};
		At<float>(b.mem,hk::kAngVelocity)=HUGE_VALF;
		Check(!ApplyContactPair(a.mem,b.mem,j,point)&&Len(Load3(a.mem,hk::kLinVelocity))==0.f,
			"saisie : invalide, aucune demi-impulsion",0.f);
		At<float>(b.mem,hk::kAngVelocity)=0.f;
		Check(ApplyContactPair(a.mem,b.mem,j,point),"saisie : paire valide",1.f);
		V3 p=Load3(a.mem,hk::kLinVelocity)*2.f+Load3(b.mem,hk::kLinVelocity)*4.f;
		V3 l=Load3(a.mem,hk::kAngVelocity)*2.f+Load3(b.mem,hk::kAngVelocity)*4.f+
			Cross(BodyCenter(a.mem),Load3(a.mem,hk::kLinVelocity)*2.f)+Cross(BodyCenter(b.mem),Load3(b.mem,hk::kLinVelocity)*4.f);
		Check(Len(p)<1e-6f&&Len(l)<1e-6f,"saisie : conservation P et L",Len(l));
		At<UInt8>(b.mem,hk::kMotionType)=hk::kFixed;
		V3 before=Load3(b.mem,hk::kLinVelocity);
		Check(Len(PointVelocity(b.mem,point))==0.f&&ApplyContactPair(a.mem,b.mem,j,point)&&Len(Load3(b.mem,hk::kLinVelocity)-before)==0.f,
			"saisie : corps fixe ignore",0.f);
	}
	// 63. file d'attente et taches : conserver les morts confirmees.
	{
		int actors[4]={};PendingPush q[3]={};
		for(int k=0;k<3;++k) {q[k].refID=k+1;q[k].ref=&actors[k];q[k].what="Mort";q[k].start=100+k;}
		q[0].confirmedFatal=true;q[2].what="Feedback";
		Check(SelectPendingSlot(q,3,4,&actors[3],"Mort",true,false,200)==&q[1],"file : remplace candidat avant mort confirmee",1.f);
		Check(SelectPendingSlot(q,3,1,&actors[0],"Mort",false,false,200)==nullptr,"file : mort confirmee non ecrasee",0.f);
		q[1].confirmedFatal=true;q[2].what="Mort";q[2].confirmedFatal=true;
		Check(SelectPendingSlot(q,3,4,&actors[3],"Mort",true,false,200)==nullptr,"file : toutes morts confirmees protegees",0.f);
		q[1].noImpact=true;
		Check(SelectPendingSlot(q,3,2,&actors[1],"Mort",true,false,200)==&q[1],"file : cause precisee par OnHit",1.f);
		MuscleTask tasks[3]={};
		for(int k=0;k<3;++k){tasks[k].refID=k+1;tasks[k].ref=&actors[k];tasks[k].start=100+k;}
		tasks[0].dying=true;
		Check(SelectMuscleSlot(tasks,3,3,4,&actors[3],true,false,200)==&tasks[1],"taches : mort prioritaire sur vivant",1.f);
		Check(SelectMuscleSlot(tasks,3,3,4,&actors[3],false,false,200)==nullptr,"taches : plafond respecte",0.f);
		tasks[1].dying=tasks[2].dying=true;
		Check(SelectMuscleSlot(tasks,3,3,4,&actors[3],true,false,200)==nullptr,"taches : pas d'interruption de mort active",0.f);
		Check(SelectMuscleSlot(tasks,3,3,1,&actors[0],true,false,200)==nullptr,"taches : pas de redemarrage sur impact",0.f);
	}

	// 64. support mobile : vitesse au point, charge et ancre locale revalidee.
	{
		FakeBody f,other;InitBody(f,{0,0,0},10.f,10.f);InitBody(other,{0,0,0},10.f,10.f);
		At<UInt8>(f.mem,hk::kMotionType)=hk::kKeyframed;
		At<float>(f.mem,hk::kLinVelocity)=2.f;At<float>(f.mem,hk::kAngVelocity+8)=1.f;
		V3 v=PointVelocity(f.mem,{1,0,0});
		Check(Len(v-V3{2,1,0})<1e-6f,"appui mobile : vitesse translation et rotation",Len(v));
		FloorSample floors[2]={{f.mem,{1,0,0},{2,1,0}},{other.mem,{0,0,0},{0,0,0}}};
		bool grounded[2]={true,true};float load[2]={0.75f,0.25f};
		Check(Len(SupportVelocity(floors,grounded,load)-V3{1.5f,0.75f,0})<1e-6f,"appui mobile : vitesse ponderee",1.5f);
		grounded[0]=false;
		Check(Len(SupportVelocity(floors,grounded,load))==0.f,"appui mobile : contact perdu ignore",0.f);
		StepAnchor anchor={};V3 start={0,0,0.5f},target={2,0,0.5f};
		Check(!CaptureStepAnchor(anchor,other.mem,f.mem,start,target),"pas mobile : destination non suivie refusee",0.f);
		Check(CaptureStepAnchor(anchor,f.mem,f.mem,start,target),"pas mobile : capture locale",1.f);
		At<float>(f.mem,hk::kCenterOfMass)=1.f;SetRot(f,AxisAngle({0,0,1},1.5707963f));
		Check(ResolveStepAnchor(anchor,f.mem,10.f,start,target)&&Len(target-V3{1,2,0.5f})<1e-4f,
			"pas mobile : suit translation et rotation",target.y);
		Check(!ResolveStepAnchor(anchor,nullptr,10.f,start,target)&&!ResolveStepAnchor(anchor,other.mem,10.f,start,target),
			"pas mobile : adresse non confirmee refusee",0.f);
		At<float>(f.mem,hk::kCenterOfMass)=100.f;
		Check(!ResolveStepAnchor(anchor,f.mem,10.f,start,target),"pas mobile : saut de plateforme refuse",0.f);
	}
	// 65. rayons et vrai filtre de contact dans un monde factice.
	{
		Dummy d;FakeBody ground;InitBody(ground,{0,0,0},10.f,10.f);
		UInt8 world[0x100]={},contacts[hk::kContactStride]={};
		UInt8* foot=d.body[4].mem;
		At<void*>(foot,hkworld::kWorldOfObject)=world;At<void*>(ground.mem,hkworld::kWorldOfObject)=world;
		At<UInt8>(ground.mem,hk::kCollisionType)=1;At<UInt8>(ground.mem,hk::kLayerType)=1;
		At<UInt8>(ground.mem,hk::kMotionType)=hk::kKeyframed;At<float>(ground.mem,hk::kLinVelocity+8)=2.f;
		At<UInt8*>(contacts,hk::kContactBody)=ground.mem;At<UInt8*>(foot,hk::kContactsArr)=contacts;
		At<UInt16>(foot,hk::kContactsSize)=At<UInt16>(foot,hk::kContactsCap)=1;
		static UInt8* mockSurface=nullptr;mockSurface=ground.mem;
		g_mockRay=[](V3 a,V3 b,V3& p,UInt8** out)->RayState
		{
			if(fabsf(a.x-b.x)+fabsf(a.y-b.y)>1e-5f) return RayState::Clear;
			p={a.x,a.y,0.f};if(out) *out=mockSurface;return RayState::Surface;
		};
		FloorSample sample={};
		Check(ReadFloorSupport(d.b,6,foot,10.f,sample)&&sample.surface==ground.mem&&sample.velocity.z==2.f,
			"appui mobile : contact et rayon concordants",sample.velocity.z);
		At<UInt16>(foot,hk::kContactsSize)=0;
		Check(!ReadFloorSupport(d.b,6,foot,10.f,sample),"appui mobile : rayon seul insuffisant",0.f);
		g_mockRay=nullptr;mockSurface=nullptr;
	}

	// 66. cycle de vie d'un acteur renverse et retour a l'animation.
	{
		MuscleTask m={};m.needsKnockdown=true;m.stepFoot=0;m.liveBalance=true;
		Check(LivingGate(m,0)==LiveGate::Wait,"vivant : attend le renversement natif",0.f);
		Check(LivingGate(m,1)==LiveGate::Drive&&m.observedKnockdown&&!m.liveBalance&&m.stepFoot==-1,
			"vivant : abandon de l'ancien equilibre debout",1.f);
		Check(LivingGate(m,2)==LiveGate::Drive,"vivant : ragdoll natif actif",1.f);
		Check(LivingGate(m,0)==LiveGate::Stop,"vivant : retour animation, arret immediat",0.f);
		m=MuscleTask{};m.nativeTask=true;
		Check(LivingGate(m,0)==LiveGate::Drive&&LivingGate(m,1)==LiveGate::Stop,"vivant : feedback distinct du renversement",1.f);
		Check(LivingGate(m,3)==LiveGate::Stop&&LivingGate(m,-1)==LiveGate::Stop,"vivant : etat non compatible",0.f);
	}
	// 67. autorite bornee et liberation progressive du feedback.
	{
		Check(LivingEnvelope(0.f,1.f)==0.f&&LivingEnvelope(1.f,1.f)==0.f,"vivant : aucune force aux bornes",0.f);
		Check(LivingEnvelope(0.05f,1.f)>0.f&&LivingEnvelope(0.05f,1.f)<1.f&&LivingEnvelope(0.5f,1.f)==1.f,
			"vivant : mise en force progressive",LivingEnvelope(0.05f,1.f));
		Check(LivingEnvelope(0.95f,1.f)<LivingEnvelope(0.85f,1.f),"vivant : liberation progressive",LivingEnvelope(0.95f,1.f));
		Check(LivingEnvelope(0.05f,0.10f)<=1.f&&LivingEnvelope(0.f,0.f)==0.f,"vivant : duree courte bornee",1.f);
		Dummy d;d.m.hasPose=true;d.m.poseCount=6;d.m.poseSignature=BodySignature(d.b,6);
		for(int k=0;k<6;++k){d.m.pose[k]=RotOf(d.body[k].mem);At<UInt8>(d.body[k].mem,hk::kMotionType)=hk::kKeyframed;}
		At<UInt8>(d.body[1].mem,hk::kMotionType)=hk::kBox;SetRot(d.body[1],AxisAngle({0,0,1},0.5f));
		Check(UpdatePartialFeedback(d.m,d.b,6,dt,0.f)==0&&Len(Load3(d.body[1].mem,hk::kAngVelocity))==0.f,
			"feedback : aucune autorite, aucune ecriture",0.f);
		Check(UpdatePartialFeedback(d.m,d.b,6,dt,0.5f)==1&&Len(Load3(d.body[1].mem,hk::kAngVelocity))>0.f&&
			Len(Load3(d.body[0].mem,hk::kAngVelocity))==0.f,"feedback : membre seul, autorite reduite",1.f);
	}
	// 68. demande de feedback identifiee par generation, meme acteur et meme image.
	{
		int actor=0;PendingPush p={};MuscleTask m={};
		p.refID=m.refID=1;p.ref=m.ref=&actor;p.feedbackSerial=m.taskSerial=7;m.nativeTask=true;m.start=100;
		Check(MatchesFeedbackTask(p,m,200),"feedback : generation valide",1.f);
		m.taskSerial=8;
		Check(!MatchesFeedbackTask(p,m,200),"feedback : ancienne demande rejetee",0.f);
		m.taskSerial=7;
		Check(!MatchesFeedbackTask(p,m,351),"feedback : demande trop ancienne",0.f);
	}

	// 69. relever : pas de redressement rapide ou sans appui, appui soutenu avant effort.
	{
		Check(ChooseRecovery(9.f,0.95f,8.f,10.f,T0,true,false)==RecoveryStage::Wait,
			"relever : vitesse excessive meme vertical",0.f);
		Check(ChooseRecovery(9.f,0.95f,0.f,10.f,T0,false,false)==RecoveryStage::Wait,
			"relever : pas de relais en plein vol",0.f);
		float stable=0.f;
		Check(GateRecovery(RecoveryStage::Raise,true,0.04f,stable)==RecoveryStage::Wait,"relever : appui trop recent",stable);
		Check(GateRecovery(RecoveryStage::Raise,true,0.04f,stable)==RecoveryStage::Wait,"relever : confirmation encore incomplete",stable);
		Check(GateRecovery(RecoveryStage::Raise,true,0.04f,stable)==RecoveryStage::Raise,"relever : appui durable",stable);
		Check(GateRecovery(RecoveryStage::Wait,false,0.04f,stable)==RecoveryStage::Wait&&stable==0.f,
			"relever : perte appui remet le compteur a zero",stable);
		Check(GateRecovery(RecoveryStage::Tuck,false,0.04f,stable)==RecoveryStage::Tuck,"relever : preparation sans soulever le tronc",0.f);
	}

	// 70. cadence et invalidation des observations apres un saut de temps.
	{
		ReactionClock clock;
		clock.Advance(0.10f,false);
		Check(clock.discontinuity&&clock.dt==0.05f,"horloge : intervalle reel signale",clock.dt);
		clock.Advance(0.016f,false);
		Check(!clock.discontinuity,"horloge : reprise normale",clock.dt);
		clock.Advance(0.065f,false);
		Check(!clock.discontinuity&&clock.dt==0.05f&&fabsf(clock.observationDt-0.065f)<1e-6f,
			"horloge : image lente, force plafonnee et mesure reelle",clock.observationDt);
		clock.SuspendUnknown();clock.Advance(0.016f,false);
		Check(clock.discontinuity,"horloge : reprise apres lecture inconnue",0.f);
		clock.Advance(1.f,true);
		Check(!clock.discontinuity&&clock.dt==0.f,"horloge : pause distincte du blocage",0.f);
		PsiSample p={};int world=0;
		p.Advance(&world,1.f);
		Check(p.Advance(&world,1.20f)<0.f&&p.initialized,"PSI : aucun rattrapage artificiel",-1.f);
		Check(fabsf(p.Advance(&world,1.22f)-0.02f)<1e-5f,"PSI : reprise apres recalage",0.02f);
		Check(p.Advance(nullptr,1.22f)<0.f&&!p.initialized,"PSI : monde disparu invalide le cache",0.f);
		Check(p.Advance(&world,1.23f)<0.f,"PSI : retour au meme monde reinitialise",-1.f);
		MuscleTask m={};m.floor.entered=m.floor.active=m.floor.sampled=true;m.floor.started=1.5f;
		m.duration=4.f;m.reflex.sampled=true;m.stepFoot=0;m.stepAnchor.surface=reinterpret_cast<UInt8*>(&world);
		m.grip[0].other=reinterpret_cast<UInt8*>(&world);m.recoveryStable=0.15f;m.braceValid[0]=true;
		ResetMotionObservations(m,1000);
		Check(!m.floor.active&&!m.floor.sampled&&m.floor.entered&&m.floor.started==1.5f&&m.duration==4.f,
			"horloge : reprise sans rallonger la mort",m.duration);
		Check(!m.reflex.sampled&&m.stepFoot==-1&&!m.stepAnchor.surface&&!m.grip[0].other&&!m.braceValid[0]&&m.recoveryStable==0.f,
			"horloge : anciennes ancres et observations oubliees",0.f);
	}
	// 71. budget de predictions optionnelles.
	{
		unsigned budget=PredictionBudget(24);
		Check(budget==8&&PredictionBudget(2)==2&&PredictionBudget(0)==0,"budget : maximum huit predictions par image",float(budget));
		int used=0;for(int i=0;i<24;++i) if(TakePredictionBudget(budget)) ++used;
		Check(used==8&&budget==0&&!TakePredictionBudget(budget),"budget : aucun depassement",float(used));
	}

	// 72. courant : integration de phase continue sur differents pas.
	{
		V3 sums[3]={};const int fps[3]={30,60,120};
		for(int j=0;j<3;++j)
		{
			float step=1.f/fps[j];
			for(int k=1;k<=fps[j]/2;++k) sums[j]=sums[j]+OscillationImpulse(123u,k*step,step,1.5f);
		}
		Check(Len(sums[0]-sums[1])<2e-4f&&Len(sums[0]-sums[2])<2e-4f,
			"courant : impulsion integree equivalente a 30/60/120 Hz",Len(sums[0]-sums[2]));
		V3 full={};for(int k=1;k<=120;++k) full=full+OscillationImpulse(123u,k/120.f,1.f/120.f,1.5f);
		Check(Len(full)<2e-4f,"courant : aucune derive sur une periode complete",Len(full));
		V3 a=OscillationImpulse(123u,0.2f,0.05f,1.5f),b=OscillationImpulse(124u,0.2f,0.05f,1.5f);
		Check(Finite(a)&&Len(a)<=4.5001f&&Len(a-b)>0.01f,"courant : amplitude bornee et phases distinctes",Len(a));
		Check(Len(OscillationImpulse(1u,0.f,dt,1.f))==0.f&&Len(OscillationImpulse(1u,1.f,0.1f,1.f))==0.f&&
			Len(OscillationImpulse(1u,1.f,dt,0.f))==0.f,"courant : intervalle ou force invalide refuse",0.f);
		FakeBody x,y;InitBody(x,{0,0,0},2.f,2.f);InitBody(y,{0,1,0},4.f,4.f);
		Check(ApplyRelativeAngularChange(x.mem,y.mem,a)&&
			Len(Load3(x.mem,hk::kAngVelocity)*2.f+Load3(y.mem,hk::kAngVelocity)*4.f)<1e-5f,
			"courant : couple interne conserve le moment angulaire",0.f);
	}
	// 73. feu : mouvement continu et direction unitaire, pas de changement abrupt de cible.
	{
		V3 a=FireDirection(123u,0.30f,0.30f),b=FireDirection(123u,0.301f,0.30f);
		Check(fabsf(Len(a)-1.f)<1e-5f&&a.z>0.f&&Len(a-b)<0.04f,"feu : cible continue et bornee",Len(a-b));
		Check(Len(a-FireDirection(124u,0.30f,0.30f))>0.01f,"feu : phases propres aux membres",1.f);
		Check(Len(FireDirection(123u,0.1f,0.f))>0.99f&&Len(FireDirection(123u,-1.f,0.3f))==0.f,
			"feu : periode limitee, temps invalide refuse",0.f);
	}

	// 74. limites souples : ne retirer que les variations d'extension du plugin.
	{
		V3 a={},b={2,0,0};
		Check(LimitExtension({0,0,0},{1.05f,0,0},{0,0,0},{0,0,0},2.f,4.f,1.f,dt,a,b)&&
			fabsf(b.x-a.x)<1e-5f&&Len(a*2.f+b*4.f-V3{8,0,0})<1e-5f,
			"portee : retire l'extension et conserve P",b.x-a.x);
		a={};b={-2,0,0};
		Check(!LimitExtension({0,0,0},{1.1f,0,0},{0,0,0},{3,0,0},2.f,4.f,1.f,dt,a,b)&&b.x==-2.f,
			"portee : retour vers le corps laisse intact",b.x);
		a={};b={0,2,0};
		Check(!LimitExtension({0,0,0},{1.1f,0,0},{0,0,0},{3,0,0},2.f,4.f,1.f,dt,a,b)&&b.y==2.f,
			"portee : mouvement tangent laisse intact",b.y);
		a={};b={1,0,0};
		Check(!LimitExtension({0,0,0},{0.5f,0,0},{0,0,0},{0,0,0},2.f,4.f,1.f,dt,a,b)&&b.x==1.f,
			"portee : mouvement normal laisse intact",b.x);
	}
	// 75. projection + limites : ne pas annuler un elan initial externe.
	{
		FakeBody f[2];Body b[2];
		InitBody(f[0],{0,0,0},2.f,2.f);InitBody(f[1],{1.1f,0,0},4.f,4.f);
		b[0]={"root",f[0].mem,-1};b[1]={"end",f[1].mem,0};
		AddLinVel(f[1].mem,{3,0,0});
		InternalMotion batch={};bool touched[kMaxBodies]={};ReachPair pair={0,1,1.f};
		bool ok=batch.Capture(b,2);
		AddLinVel(f[0].mem,{-2,0,0});AddLinVel(f[1].mem,{1,0,0});
		ok=ok&&batch.Project(b,nullptr,10.f,10.f,touched,&pair,1,dt);
		Check(ok&&Len(Load3(f[0].mem,hk::kLinVelocity))<1e-5f&&Len(Load3(f[1].mem,hk::kLinVelocity)-V3{3,0,0})<1e-5f,
			"portee : projection conserve elan externe",Load3(f[1].mem,hk::kLinVelocity).x);
		Dummy d;CaptureLimbLengths(d.m,d.b,6);
		ReachPair pairs[4];UInt32 signature=BodySignature(d.b,6);
		Check(BuildReachPairs(d.m,d.b,6,signature,pairs)==2&&BuildReachPairs(d.m,d.b,6,signature^1u,pairs)==0,
			"portee : mesures revalidees avec signature",2.f);
		CaptureLimbLengths(d.m,d.b,0);
		Check(d.m.geometrySignature==0&&d.m.legRest[0]==0.f,"portee : mesures perimees effacees",0.f);
	}

	// 76. coordination : la pose memorisee libere aussi son amortissement.
	{
		JointAuthority a=PoseAuthority(true,false,0.f,false,1.f,false,0.f);
		Check(a.spring==1.f&&a.damping==1.f,"coordination : pose libre conservee",a.damping);
		JointAuthority guard=PoseAuthority(true,false,1.f,false,1.f,false,0.f);
		Check(guard.spring<0.21f&&guard.damping>0.f&&guard.damping<0.36f,
			"coordination : bras protecteur, ressort et frein reduits",guard.damping);
		JointAuthority wound=PoseAuthority(true,false,0.f,false,1.f,true,1.f);
		Check(fabsf(wound.spring-0.35f)<1e-6f&&fabsf(wound.damping-0.5f)<1e-6f,
			"coordination : geste vers blessure prioritaire",wound.damping);
		JointAuthority step=PoseAuthority(false,true,0.f,true,0.2f,false,0.f);
		Check(fabsf(step.spring-0.2f)<1e-6f&&step.damping<0.5f&&step.damping>0.3f,
			"coordination : jambe qui fait un pas liberee",step.damping);
		JointAuthority support=PoseAuthority(false,true,0.f,false,0.2f,false,0.f);
		Check(support.spring==1.f&&support.damping==1.f,"coordination : jambe porteuse non affaiblie",support.damping);
		JointAuthority torso=PoseAuthority(false,false,1.f,true,0.f,true,1.f);
		Check(torso.spring==1.f&&torso.damping==1.f,"coordination : tronc distinct des membres",torso.damping);
	}

	// 77. trajectoire du pas : continuite des vitesses aux deux extremites.
	{
		V3 start={-1,0,0},target={2,4,0.5f},arc={0.4f,0,0};
		float lift=1.5f;
		V3 a=AdaptiveStepTarget(start,target,arc,lift,0.f),b=AdaptiveStepTarget(start,target,arc,lift,1.f);
		Check(Len(a-start)<1e-6f&&Len(b-target)<1e-6f,"pas : extremites exactes",Len(b-target));
		V3 mid=AdaptiveStepTarget(start,target,arc,lift,0.5f);
		Check(Len(mid-((start+target)*0.5f+arc+V3{0,0,lift}))<1e-6f,"pas : hauteur et arc au milieu",mid.z);
		float du=0.001f;
		V3 v0=(AdaptiveStepTarget(start,target,arc,lift,du)-a)*(1.f/du);
		V3 v1=(b-AdaptiveStepTarget(start,target,arc,lift,1.f-du))*(1.f/du);
		Check(Len(v0)<0.04f&&Len(v1)<0.04f,"pas : depart et arrivee sans saut de vitesse",fmaxf(Len(v0),Len(v1)));
		Check(Len(AdaptiveStepTarget(start,target,arc,lift,-0.5f)-a)<1e-6f&&
			Len(AdaptiveStepTarget(start,target,arc,lift,1.5f)-b)<1e-6f,"pas : trajectoire bornee au terme",0.f);
	}
	// 78. fin du pas : arrivee estimee, delai borne et perte d'appui.
	{
		Check(fabsf(AdaptiveStepElapsed(0xFFFFFFF0u,0x00000010u)-0.032f)<1e-6f,
			"pas : horloge robuste au retour a zero",0.032f);
		Check(AdaptiveStepState(0.2f,0.4f,true,true)==StepState::Continue,"pas : pas de fin prematuree",0.f);
		Check(AdaptiveStepState(0.4f,0.4f,true,true)==StepState::Landed,"pas : arrivee valide",0.f);
		Check(AdaptiveStepState(0.45f,0.4f,true,false)==StepState::Continue,"pas : courte phase de pose",0.f);
		Check(AdaptiveStepState(0.51f,0.4f,true,false)==StepState::Aborted&&
			AdaptiveStepState(1.13f,1.f,true,false)==StepState::Aborted,"pas : prolongation limitee",0.f);
		Check(AdaptiveStepState(0.2f,0.4f,false,false)==StepState::Aborted&&
			AdaptiveStepState(0.2f,0.f,true,false)==StepState::Aborted,"pas : perte appui ou duree invalide",0.f);
		Check(StepLandingReady({0,0,0},{0.5f,0,0},{0,0,1},10.f,1.f)&&
			!StepLandingReady({0,0,0},{2,0,0},{0,0,0},10.f,1.f)&&
			!StepLandingReady({0,0,0},{0,0,0},{5,0,0},10.f,1.f),
			"pas : proximite et vitesse relative requises",0.f);
	}
	// 79. integrer le changement d'etat dans le vrai controleur sur mannequin.
	{
		auto prep=[](Dummy& d,V3 target)
		{
			d.m.dying=true;d.m.stepFoot=0;d.m.stepStarted=1000;d.m.stepDur=0.4f;
			d.m.stepEnd=1400;d.m.stepStart=BodyCenter(d.body[4].mem);d.m.stepTarget=target;
			d.m.adaptiveLift=1.f;
		};
		auto run=[](Dummy& d,DWORD now)
		{
			bool touched[kMaxBodies]={};const char* why="";
			return BalanceHumanoid(d.m,d.b,6,1,0,0.1f,1.f/60.f,1.f,now,touched,why);
		};
		Dummy a;prep(a,BodyCenter(a.body[4].mem));
		Check(run(a,1401)&&a.m.stepFoot==-1&&a.m.balanceGrounded[0]&&a.m.balanceGrounded[1],
			"pas controleur : pose confirme l'appui dans la meme image",0.f);
		Dummy b;prep(b,BodyCenter(b.body[4].mem)+V3{0,3,0});
		Check(run(b,1440)&&b.m.stepFoot==0&&!b.m.balanceGrounded[0]&&b.m.balanceGrounded[1],
			"pas controleur : pas d'appui fictif pendant la pose",0.f);
		Dummy c;prep(c,BodyCenter(c.body[4].mem)+V3{0,3,0});
		Check(run(c,1510)&&c.m.stepFoot==-1&&!c.m.balanceGrounded[0]&&c.m.balanceGrounded[1],
			"pas controleur : abandon sans appui fictif",0.f);
		Dummy d;prep(d,BodyCenter(d.body[4].mem)+V3{0,3,0});d.m.legPower[1]=0.f;
		Check(run(d,1200)&&d.m.stepFoot==-1&&!d.m.balanceGrounded[0],
			"pas controleur : abandon si la jambe porteuse lache",0.f);
	}

	// 80. Contrepoids : depend de l'observation, pas d'une phase temporelle libre.
	{
		BalanceArmObservation a={{0,0,1},{},{},{},10.f,1.f,0.f,true};
		Check(BalanceArmDemand(a,false)==0.f&&BalanceArmDemand(a,true)>=0.45f,
			"bras equilibre : repos et engagement du pas",0.f);
		a.angular={0,0,5};
		Check(BalanceArmDemand(a,false)==0.f,"bras equilibre : pas de faux desequilibre en lacet pur",0.f);
		a.angular={0,2,0};
		Check(BalanceArmDemand(a,false)>0.7f,"bras equilibre : rotation du tronc detectee",BalanceArmDemand(a,false));
		a.angular={};a.velocity={8,0,0};
		Check(BalanceArmDemand(a,false)>0.5f,"bras equilibre : vitesse relative detectee",BalanceArmDemand(a,false));
		a.velocity={};a.spine=Norm(V3{0.6f,0,0.8f});
		Check(BalanceArmDemand(a,false)>0.6f,"bras equilibre : inclinaison detectee",BalanceArmDemand(a,false));
		a.spine={0,0,1};a.imbalance=0.8f;
		Check(BalanceArmDemand(a,false)>=0.8f,"bras equilibre : point de capture prioritaire",BalanceArmDemand(a,false));
		a.valid=false;
		Check(BalanceArmDemand(a,true)==0.f,"bras equilibre : observation invalide refusee",0.f);
	}
	// 81. Cibles bornees et symetriques, puis coordination avec le pas et le tronc.
	{
		BalanceArmObservation a={{0,0,1},{},{},{},10.f,1.f,0.f,true};
		V3 left,right,baseL,baseR;
		bool ok=BalanceArmGoal(a,{-1,0,0},{0,1,0},0,-1,{},0.f,0.f,2.f,left)&&
			BalanceArmGoal(a,{1,0,0},{0,1,0},1,-1,{},0.f,0.f,2.f,right);
		Check(ok&&fabsf(left.x+right.x)<1e-6f&&fabsf(left.y-right.y)<1e-6f&&fabsf(left.z-right.z)<1e-6f,
			"bras equilibre : cibles de repos symetriques",left.z);
		BalanceArmGoal(a,{-1,0,0},{0,1,0},0,-1,{},0.f,0.8f,2.f,baseL);
		BalanceArmGoal(a,{1,0,0},{0,1,0},1,-1,{},0.f,0.8f,2.f,baseR);
		ok=BalanceArmGoal(a,{-1,0,0},{0,1,0},0,0,{0,5,0},0.5f,0.8f,2.f,left)&&
			BalanceArmGoal(a,{1,0,0},{0,1,0},1,0,{0,5,0},0.5f,0.8f,2.f,right);
		Check(ok&&left.y<baseL.y-0.1f&&right.y>baseR.y+0.1f,"bras equilibre : alternance opposee a la jambe mobile",right.y-left.y);
		V3 reversed;
		Check(BalanceArmGoal(a,{1,0,0},{0,1,0},1,1,{0,5,0},0.5f,0.8f,2.f,reversed)&&reversed.y<baseR.y,
			"bras equilibre : alternance inverse au changement de jambe",reversed.y);
		V3 start,end;
		Check(BalanceArmGoal(a,{1,0,0},{0,1,0},1,0,{0,5,0},0.f,0.8f,2.f,start)&&
			BalanceArmGoal(a,{1,0,0},{0,1,0},1,0,{0,5,0},1.f,0.8f,2.f,end)&&
			Len(start-baseR)<1e-6f&&Len(end-baseR)<1e-6f,"bras equilibre : pas de saut aux bornes du pas",Len(end-baseR));
		a.angular={0,2,0};
		Check(BalanceArmGoal(a,{1,0,0},{0,1,0},1,-1,{},0.f,0.8f,2.f,right)&&right.z<baseR.z,
			"bras equilibre : geste sensible au sens de rotation",right.z);
		a.angular={0,-2,0};
		Check(BalanceArmGoal(a,{1,0,0},{0,1,0},1,-1,{},0.f,0.8f,2.f,right)&&right.z>baseR.z,
			"bras equilibre : geste inverse quand le tronc tourne inversement",right.z);
		a.capture={100,0,0};a.imbalance=1.f;a.angular={0,100,0};
		Check(BalanceArmGoal(a,{1,0,0},{0,1,0},1,0,{-100,0,0},0.5f,1.f,2.f,right)&&
			right.x>0.f&&Len(right)<=1.8601f,"bras equilibre : portee et cote anatomique bornes",Len(right));
		Check(BalanceArmGoal(a,{},{0,1,0},1,-1,{},0.f,1.f,2.f,right)&&right.x>0.f&&
			!BalanceArmGoal(a,{},{},1,-1,{},0.f,1.f,2.f,left),"bras equilibre : repli anatomique ou abandon",right.x);
		a.valid=false;
		Check(!BalanceArmGoal(a,{1,0,0},{0,1,0},1,-1,{},0.f,1.f,2.f,right),
			"bras equilibre : aucune cible depuis un echantillon invalide",0.f);
	}
	// 82. Observation integree au controleur et reinitialisation.
	{
		Dummy d;d.m.dying=true;
		AddAngVel(d.body[0].mem,{0,1,0});AddAngVel(d.body[1].mem,{0,1,0});
		bool touched[kMaxBodies]={};const char* why="";
		bool ok=BalanceHumanoid(d.m,d.b,6,1,0,0.1f,dt,1.f,1000,touched,why);
		Check(ok&&d.m.balanceArmSample.valid&&Len(d.m.balanceArmSample.angular-V3{0,1,0})<1e-5f&&
			Len(Load3(d.body[1].mem,hk::kAngVelocity)-d.m.balanceArmSample.angular)>1e-3f,
			"bras equilibre : mesure avant rappel angulaire du tronc",d.m.balanceArmSample.angular.y);
		d.m.balanceArmDemand=0.8f;d.m.balanceArmInitialized[0]=d.m.balanceArmInitialized[1]=true;
		ResetMotionObservations(d.m,1001);
		Check(!d.m.balanceArmSample.valid&&d.m.balanceArmDemand==0.f&&!d.m.balanceArmInitialized[0]&&!d.m.balanceArmInitialized[1],
			"bras equilibre : remise a zero apres discontinuite",0.f);
	}

	// 83. vitalite : enveloppe continue et limite de duree inchangee.
	{
		Check(StandVitality(0.f,2.f,0.5f)==1.f&&StandVitality(1.f,2.f,0.5f)==1.f,
			"affaissement : maintien avant le relachement",1.f);
		Check(fabsf(StandVitality(1.5f,2.f,0.5f)-0.5f)<1e-6f&&
			StandVitality(2.f,2.f,0.5f)==0.f&&StandVitality(3.f,2.f,0.5f)==0.f,
			"affaissement : termine a la duree prevue",0.f);
		Check(StandVitality(1.001f,2.f,0.5f)>0.99999f&&StandVitality(1.999f,2.f,0.5f)<0.00001f,
			"affaissement : pente douce aux extremites",StandVitality(1.999f,2.f,0.5f));
		Check(StandVitality(0.f,0.f,0.5f)==0.f&&StandVitality(-1.f,2.f,0.5f)==0.f,
			"affaissement : intervalle invalide refuse",0.f);
		Check(StandVitality(1.4f,1.5f,0.5f)<StandVitality(1.4f,2.f,0.5f),
			"affaissement : raccourcissement apres impact",0.f);
		Check(StandPoseScale(0.f,0.4f)==0.4f&&StandPoseScale(1.f,0.4f)==1.f&&
			StandPoseScale(0.5f,0.f)==0.5f,"affaissement : pose converge vers reglage de chute",0.f);
	}
	// 84. Relachement local, appui charge et hauteur desiree.
	{
		float healthy=KneeYieldDemand(1.f,1.f,1.f,0.7f,0.5f,true);
		float unloaded=KneeYieldDemand(1.f,0.3f,0.f,1.f,0.f,false);
		float loaded=KneeYieldDemand(1.f,0.3f,0.8f,0.7f,0.5f,true);
		Check(healthy==0.f&&loaded>unloaded&&unloaded>0.f,"genou : faiblesse et charge requises",loaded);
		Check(KneeYieldDemand(0.f,0.f,1.f,0.f,10.f,true)==1.f,
			"genou : demande bornee",1.f);
		float a=SmoothKneeYield(0.f,0.8f,0.04f,1.f);
		float b=SmoothKneeYield(SmoothKneeYield(0.f,0.8f,0.02f,1.f),0.8f,0.02f,1.f);
		Check(a>0.f&&a<0.8f&&fabsf(a-b)<1e-6f,"genou : relachement continu independant du pas",a);
		Check(SmoothKneeYield(a,0.f,0.04f,1.f)<a&&SmoothKneeYield(a,0.f,0.f,1.f)==a,
			"genou : reprise de charge graduelle, pas nul",a);
		float load[2]={0.2f,0.8f},y[2]={0.8f,0.f};
		float h1=StanceHeight(10.f,0.4f,1.f,load,y);
		y[1]=0.8f;
		float h2=StanceHeight(10.f,0.4f,1.f,load,y);
		Check(h2<h1&&h1<10.f&&h2>=6.f,"genou : affaissement pondere par charge",h2);
		Check(StanceHeight(10.f,0.f,0.f,load,y)==10.f&&
			fabsf(StanceHeight(10.f,0.4f,0.f,load,y)-6.f)<1e-5f,"genou : amplitude fSag respectee",0.f);
		JointAuthority full=StanceLegAuthority(1.f,1.f,0.f),weak=StanceLegAuthority(0.5f,0.3f,0.7f);
		Check(full.spring==1.f&&full.damping==1.f&&weak.spring<0.5f&&weak.damping<0.5f,
			"genou : rappel et amortissement relaches ensemble",weak.damping);
		JointAuthority empty=StanceLegAuthority(0.f,0.f,1.f);
		Check(empty.spring==0.f&&empty.damping>0.f&&empty.damping<0.15f,
			"genou : faible amortissement residuel sans rappel",empty.damping);
	}
	// 85. Integration sur mannequin : une jambe faible cede davantage,
	// la reaction lineaire reste opposee et la vitalite ne remonte pas.
	{
		Dummy d;d.m.dying=true;d.m.legPower[0]=0.25f;
		bool touched[kMaxBodies]={};const char* why="";
		bool ok=BalanceHumanoid(d.m,d.b,6,1,0,0.1f,dt,0.8f,1000,touched,why);
		V3 momentum={};for(int k=0;k<6;++k) momentum=momentum+Load3(d.body[k].mem,hk::kLinVelocity)*MassOf(d.body[k].mem);
		Check(ok&&d.m.stanceObserved&&d.m.kneeYield[0]>d.m.kneeYield[1]&&d.m.kneeYield[1]>0.f,
			"affaissement : jambe blessee cede plus",d.m.kneeYield[0]);
		Check(Len(momentum)<1e-3f,"affaissement : conservation lineaire",Len(momentum));
		ok=BalanceHumanoid(d.m,d.b,6,1,0,0.1f,dt,0.9f,1017,touched,why);
		Check(ok&&fabsf(d.m.stanceVital-0.8f)<1e-6f,"affaissement : vitalite ne remonte pas",d.m.stanceVital);
		float previous=d.m.kneeYield[0];
		ResetMotionObservations(d.m,1034);
		Check(d.m.stanceObserved&&d.m.stanceVital==0.8f&&d.m.kneeYield[0]==previous,
			"affaissement : recalage ne restaure pas la force",previous);
		Dummy legacy;ok=BalanceHumanoid(legacy.m,legacy.b,6,1,0,0.1f,dt,0.8f,1000,touched,why);
		Check(ok&&!legacy.m.stanceObserved&&legacy.m.kneeYield[0]==0.f,"affaissement : ancien controleur inchange",0.f);
	}

	// 86. Impact local : gravite seule, hauteur et approche descendante.
	{
		Check(LandingImpulseScore(-4.f,-4.196f,-9.8f,0.02f,0.f,1.f,3.f)==0.f,
			"contact : pas de choc en chute libre",0.f);
		float a=LandingImpulseScore(-4.f,0.f,-9.8f,0.02f,0.f,1.f,3.f);
		Check(a>0.9f&&LandingImpulseScore(-4.f,0.f,-9.8f,0.02f,0.20f,1.f,3.f)<a,
			"contact : deceleration basse prioritaire",a);
		Check(LandingImpulseScore(-4.f,0.f,-9.8f,0.02f,0.5f,1.f,3.f)==0.f&&
			LandingImpulseScore(2.f,4.f,-9.8f,0.02f,0.f,1.f,3.f)==0.f,
			"contact : os haut ou mouvement montant refuses",0.f);
		Check(LandingImpulseScore(-4.f,0.f,-9.8f,0.2f,0.f,1.f,3.f)==0.f,
			"contact : intervalle discontinu refuse",0.f);
		Check(LandingBoneRegion("Bip01 L Hand")==LandingRegion::LeftArm&&
			LandingBoneRegion("Bip01 R Calf")==LandingRegion::RightLeg&&
			LandingBoneRegion("Bip01 Head")==LandingRegion::Head&&
			LandingBoneRegion("Bip01 Spine2")==LandingRegion::Torso&&
			LandingBoneRegion("unknown")==LandingRegion::None,"contact : regions anatomiques",0.f);
	}
	// 87. Corps simules : choc local, signatures, option native.
	{
		FakeBody f[3];Body b[3];
		InitBody(f[0],{0,0,0.20f},5.f,1.f);
		InitBody(f[1],{0,0,0.f},1.f,1.f);
		InitBody(f[2],{0,0,0.8f},1.f,1.f);
		b[0]={"Bip01 Spine2",f[0].mem,-1};
		b[1]={"Bip01 L Hand",f[1].mem,0};b[2]={"Bip01 Head",f[2].mem,0};
		for(int k=0;k<3;++k) AddLinVel(f[k].mem,{0,0,-4});
		UInt32 sig=BodySignature(b,3);LandingContact contact={};
		RememberLanding(contact,b,3,sig,{0,0,-4});
		At<float>(f[1].mem,hk::kLinVelocity+8)=0.f;
		At<float>(f[2].mem,hk::kLinVelocity+8)=0.f;
		At<float>(f[0].mem,hk::kLinVelocity+8)=-3.f;
		LandingMotion a=MeasureLandingMotion(b,3,0,{0,0,-2.14f});
		ObserveLanding(contact,b,3,sig,a,{0,0,-9.8f},1.f,0.02f,false,false);
		Check(a.valid&&contact.region==LandingRegion::LeftArm&&contact.pulse>0.5f,
			"contact : main basse detectee, tete haute ignoree",contact.pulse);
		Check(LandingJointScale(contact,LandingRegion::LeftArm)<LandingJointScale(contact,LandingRegion::RightArm),
			"contact : relachement local asymetrique",LandingJointScale(contact,LandingRegion::LeftArm));
		LandingContact native={};native.signature=sig;
		for(int k=0;k<3;++k) {native.sampled[k]=true;native.previousVz[k]=-4.f;}
		native.comSampled=true;native.previousComVz=-4.f;
		ObserveLanding(native,b,3,sig,a,{0,0,-9.8f},1.f,0.02f,false,true);
		Check(native.region==LandingRegion::None&&native.pulse==0.f,
			"contact : mode natif refuse sans contact",native.pulse);
		RememberLanding(contact,b,3,sig,{0,0,-2.14f});
		ObserveLanding(contact,b,3,sig^1u,a,{0,0,-9.8f},1.f,0.02f,false,false);
		Check(contact.region==LandingRegion::None&&contact.pulse==0.f&&!contact.comSampled,
			"contact : ancien squelette invalide",contact.pulse);
	}
	// 88. Roulade, rebond et extinction musculaire au sol.
	{
		LandingMotion a={0.2f,0.f,2.f,4.f,2.f,4.f,0.f,true};
		float roll=LandingRollDemand(a,1.f,9.8f,true);
		Check(roll>0.2f&&LandingRollDemand(a,1.f,9.8f,false)==0.f,
			"roulade : mouvement bas et indice d'appui requis",roll);
		a.vz=4.f;Check(LandingRollDemand(a,1.f,9.8f,true)==0.f,"roulade : rebond montant libre",0.f);
		a.vz=0.f;a.height=0.8f;Check(LandingRollDemand(a,1.f,9.8f,true)==0.f,"roulade : pose haute refusee",0.f);
		GroundRest rest={};
		Check(GroundResidualWeight(rest,0.f,3.f,0.02f,true,true)==1.f&&
			GroundResidualWeight(rest,1.5f,3.f,0.02f,true,true)>0.f&&!rest.releasing,
			"repos : aucune coupure prematuree",0.f);
		for(int k=0;k<20;++k) GroundResidualWeight(rest,1.96f+k*0.02f,3.f,0.02f,true,true);
		Check(rest.releasing&&rest.releaseAt>=1.95f,"repos : relachement final apres calme",rest.releaseAt);
		float releaseAt=rest.releaseAt;
		Check(GroundResidualWeight(rest,releaseAt+0.12f,3.f,0.02f,false,false)>0.f&&
			GroundResidualWeight(rest,releaseAt+0.26f,3.f,0.02f,true,false)==0.f&&rest.releasing&&rest.releaseAt==releaseAt,
			"repos : aucun redemarrage apres rebond",0.f);
		GroundRest moving={};
		for(int k=0;k<30;++k) GroundResidualWeight(moving,2.f+k*0.02f,3.f,0.02f,true,false);
		Check(!moving.releasing&&GroundResidualWeight(moving,3.f,3.f,0.02f,true,false)==0.f,
			"repos : duree maximale respectee meme en mouvement",0.f);
		MuscleTask m={};m.landing.pulse=1.f;m.landing.recent=0.4f;
		m.floorRest.releasing=true;m.floorRest.releaseAt=2.f;m.floorRest.quiet=0.4f;
		m.floor.entered=true;m.floor.started=1.f;m.duration=4.f;m.floorBlend=0.8f;
		ResetMotionObservations(m,1000);
		Check(m.landing.pulse==0.f&&m.floorBlend==0.f&&m.floorRest.quiet==0.f&&m.floorRest.releasing&&
			m.floorRest.releaseAt==2.f&&m.floor.entered&&m.duration==4.f,
			"repos : recalage sans nouvelle duree",0.f);
	}

	// Pour information (pas un test) : ce qu'il fait selon la force de la poussee, sur 5 secondes
	printf("\nPoussee (x h0/T0)  ->  resultat sur 5 s\n");
	for (float push : {0.1f, 0.2f, 0.4f, 0.6f, 0.9f, 1.3f, 1.8f})
	{
		Dummy d;
		for (int k = 0; k < 2; ++k) At<float>(d.body[k].mem, hk::kLinVelocity + 4) = push * 10.f / T0;
		const char* why = "";
		bool ok = true;
		int i = 0;
		for (; i < 300 && ok; ++i) ok = d.Step(i * dt, dt, 1.f, why);
		printf("  %.1f  ->  %d pas, %s%s, bassin a y = %.1f\n", push, d.m.steps, ok ? "reste debout" : "tombe : ", ok ? "" : why,
			BodyCenter(d.body[0].mem).y);
	}

	printf(g_failed ? "\n%d ECHEC(S)\n" : "\nTous les tests passent.\n", g_failed);
	return g_failed;
}
