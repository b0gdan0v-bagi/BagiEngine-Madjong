// Railway settings of the bagi-mahjong service, the web build of the game (Infrastructure as Code; Railway reads
// no railway.json after 2026-12-01). The partial "mahjong-web" owns only this service: apply leaves mahjong-rooms, the
// other service of the project, alone. Variables (the sign-in and match-store ones: docs/deploy-google-signin.md) stay
// unmanaged: `railway variables`, never here.
//   cd web && npm install && railway config plan && railway config apply
// The deploy itself: docs/web.md, "Deploy to Railway" (engine/tools/web/build_and_deploy.py --deploy).
import { defineRailway, project, service, volume } from "railway/iac";

export const partial = "mahjong-web";

export default defineRailway(() => {
  const web = service("bagi-mahjong", {
    build: { builder: "DOCKERFILE", dockerfilePath: "Dockerfile" },
    deploy: {
      restartPolicyType: "ON_FAILURE",
      restartPolicyMaxRetries: 5,
      limitOverride: { containers: { cpu: 4, memoryBytes: 3000000000 } },
    },
    healthcheck: "/healthz",
    healthcheckTimeout: 60,
    replicas: { sfo: 1 },
    // The match store of serve.py ("Match logs" in engine/tools/web/CLAUDE.md). The volume exists already: it is adopted
    // by its name, and region and size are those it has now (the plan shows a change when they differ); leaving it out
    // would make `config apply` detach it, and the stored matches with it. A resize made in the dashboard must be
    // copied into `sizeMB` before the next apply; never apply a plan that changes the existing volume (a volume cannot
    // shrink).
    volumeMounts: { "/data": volume("bagi-mahjong-volume", { region: "sfo", sizeMB: 5000 }) },
  });

  return project("games and servers", {
    variables: { managed: false },
    resources: [web],
  });
});
