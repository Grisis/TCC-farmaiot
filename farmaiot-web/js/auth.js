const userPool = new AmazonCognitoIdentity.CognitoUserPool(CONFIG.cognito);
let cognitoUser = null;

function login() {
  const email = document.getElementById('email').value;
  const password = document.getElementById('password').value;
  document.getElementById('login-error').textContent = '';

  const authDetails = new AmazonCognitoIdentity.AuthenticationDetails({
    Username: email,
    Password: password
  });

  cognitoUser = new AmazonCognitoIdentity.CognitoUser({
    Username: email,
    Pool: userPool
  });

  cognitoUser.authenticateUser(authDetails, {
    onSuccess: () => {
      document.getElementById('login-screen').style.display = 'none';
      document.getElementById('dashboard').style.display = 'block';
      preencherDatasPadrao();
      carregarDados();
      iniciarAutoRefresh();
    },
    onFailure: () => {
      document.getElementById('login-error').textContent = 'E-mail ou senha incorretos.';
    },
    newPasswordRequired: () => {
      document.getElementById('login-screen').style.display = 'none';
      document.getElementById('new-password-screen').style.display = 'flex';
    }
  });
}

function setNewPassword() {
  const newPassword = document.getElementById('new-password').value;
  const name = document.getElementById('new-name').value;
  document.getElementById('new-password-error').textContent = '';

  cognitoUser.completeNewPasswordChallenge(newPassword, { name: name }, {
    onSuccess: () => {
      document.getElementById('new-password-screen').style.display = 'none';
      document.getElementById('dashboard').style.display = 'block';
      preencherDatasPadrao();
      carregarDados();
      iniciarAutoRefresh();
    },
    onFailure: () => {
      document.getElementById('new-password-error').textContent =
        'Senha inválida. Use letras maiúsculas, minúsculas, números e caracteres especiais.';
    }
  });
}

function logout() {
  pararAutoRefresh();
  if (cognitoUser) cognitoUser.signOut();
  document.getElementById('dashboard').style.display = 'none';
  document.getElementById('login-screen').style.display = 'flex';
}
