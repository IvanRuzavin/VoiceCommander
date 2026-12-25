/* Copy to secrets.h (git-ignored) and fill in. It all ends up in the firmware image. */
#ifndef VC_SECRETS_H
#define VC_SECRETS_H

/* A 2.4 GHz network. */
#define WIFI_SSID     "network"
#define WIFI_PASSWORD "password"

/* Optional: control the SoVa DigiFrame. Use an account made for this board, allowed to
 * write digiframe/control in the app's firestore.rules. Leave the e-mail empty to turn it off. */
#define FIREBASE_PROJECT_ID     "your-project-id"
#define FIREBASE_API_KEY        "AIza-replace-me"
#define FIREBASE_VOICE_EMAIL    ""
#define FIREBASE_VOICE_PASSWORD ""

#endif
