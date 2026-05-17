// Copie este arquivo para config.js e preencha com suas credenciais AWS.
// NUNCA versione config.js no Git.
const CONFIG = {
  cognito: {
    UserPoolId: 'REGIAO_XXXXXXXXX',       // ex: sa-east-1_AbCdEfGhI
    ClientId:   'XXXXXXXXXXXXXXXXXXXXXXXXXX', // App client ID do Cognito
    region:     'sa-east-1'
  },
  api: {
    url:      'https://SEU_ID.execute-api.REGIAO.amazonaws.com/default/farmaiot-get-dados',
    comandos: 'https://SEU_ID.execute-api.REGIAO.amazonaws.com/default/farmaiot-comandos'
  }
};
