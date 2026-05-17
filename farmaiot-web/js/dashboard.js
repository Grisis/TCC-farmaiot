let grafico = null;
let dadosGlobais = [];
let intervaloAtualizacao = null;

// ------------------------------------------------------------
//  getIdToken() — assíncrono correto
// ------------------------------------------------------------
function getIdToken() {
  return new Promise((resolve) => {
    const userPool = new AmazonCognitoIdentity.CognitoUserPool(CONFIG.cognito);
    const cognitoUser = userPool.getCurrentUser();
    if (!cognitoUser) { resolve(null); return; }
    cognitoUser.getSession((err, session) => {
      if (err || !session.isValid()) { resolve(null); return; }
      resolve(session.getIdToken().getJwtToken());
    });
  });
}

// ------------------------------------------------------------
//  verificarSessaoAtiva() — evita login após F5
// ------------------------------------------------------------
function verificarSessaoAtiva() {
  const userPool = new AmazonCognitoIdentity.CognitoUserPool(CONFIG.cognito);
  const cognitoUser = userPool.getCurrentUser();
  if (!cognitoUser) {
    document.getElementById('login-screen').style.display = 'flex';
    return;
  }
  cognitoUser.getSession((err, session) => {
    if (err || !session.isValid()) {
      document.getElementById('login-screen').style.display = 'flex';
      return;
    }
    document.getElementById('login-screen').style.display = 'none';
    document.getElementById('dashboard').style.display = 'block';
    preencherDatasPadrao();
    carregarDados();
    iniciarAutoRefresh();
  });
}

// ------------------------------------------------------------
//  carregarDados()
// ------------------------------------------------------------
async function carregarDados(inicio = null, fim = null) {
  try {
    const token = await getIdToken();
    if (!token) { console.warn('Token não encontrado.'); return null; }

    let url = CONFIG.api.url;
    if (inicio && fim) {
      url += `?inicio=${inicio.toISOString()}&fim=${fim.toISOString()}`;
    }

    const response = await fetch(url, { headers: { 'Authorization': token } });
    if (response.status === 401 || response.status === 403) {
      console.error('Acesso negado.'); return null;
    }

    const dados = await response.json();

    if (!inicio && !fim) {
      dadosGlobais = dados;
      const agora = new Date();
      const umaHoraAtras = new Date(agora.getTime() - 60 * 60 * 1000);
      const dadosUltimaHora = dados.filter(d => new Date(d.timestamp) >= umaHoraAtras);
      renderizarGrafico(dadosUltimaHora.length > 0 ? dadosUltimaHora : dados);
      atualizarSetpointAtual(dados);
      atualizarHoraUltimaAtualizacao();
    }

    return dados;
  } catch (err) {
    console.error('Erro ao carregar dados:', err);
    return null;
  }
}

// ------------------------------------------------------------
//  atualizarGraficoPorPeriodo()
// ------------------------------------------------------------
async function atualizarGraficoPorPeriodo() {
  const dataInicio = document.getElementById('data-inicio').value;
  const horaInicio = document.getElementById('hora-inicio').value;
  const dataFim    = document.getElementById('data-fim').value;
  const horaFim    = document.getElementById('hora-fim').value;

  if (!dataInicio || !horaInicio || !dataFim || !horaFim) return;
  const inicio = new Date(`${dataInicio}T${horaInicio}:00`);
  const fim    = new Date(`${dataFim}T${horaFim}:59`);
  if (inicio >= fim) return;

  const dados = await carregarDados(inicio, fim);
  if (dados && dados.length > 0) renderizarGrafico(dados);
  else alert('Nenhum dado encontrado para o período selecionado.');
}

// ------------------------------------------------------------
//  renderizarGrafico()
// ------------------------------------------------------------
function renderizarGrafico(dados) {
  if (!dados || dados.length === 0) return;

  const ordenados = [...dados].sort((a, b) =>
    new Date(a.timestamp) - new Date(b.timestamp));

  const labels = ordenados.map(d =>
    new Date(d.timestamp).toLocaleString('pt-BR', {
      day: '2-digit', month: '2-digit',
      hour: '2-digit', minute: '2-digit'
    })
  );

  const temperaturas = ordenados.map(d => {
    const p = typeof d.payload === 'string' ? JSON.parse(d.payload) : d.payload;
    return parseFloat(p.temperatura);
  });

  const setpoints = ordenados.map(d => {
    const p = typeof d.payload === 'string' ? JSON.parse(d.payload) : d.payload;
    return p.setpoint != null ? parseFloat(p.setpoint) : null;
  });

  document.getElementById('temp-atual').textContent =
    temperaturas[temperaturas.length - 1].toFixed(1) + '°C';
  document.getElementById('temp-min').textContent =
    Math.min(...temperaturas).toFixed(1) + '°C';
  document.getElementById('temp-max').textContent =
    Math.max(...temperaturas).toFixed(1) + '°C';

  if (grafico) grafico.destroy();
  const ctx = document.getElementById('grafico').getContext('2d');
  grafico = new Chart(ctx, {
    type: 'line',
    data: {
      labels,
      datasets: [
        {
          label: 'Temperatura (°C)',
          data: temperaturas,
          borderColor: '#2d6a4f',
          backgroundColor: 'rgba(45,106,79,0.1)',
          tension: 0.4, fill: true, pointRadius: 4
        },
        {
          label: 'Setpoint (°C)',
          data: setpoints,
          borderColor: '#e07b39',
          backgroundColor: 'transparent',
          borderDash: [6, 3],
          tension: 0.4, fill: false, pointRadius: 3
        }
      ]
    },
    options: {
      responsive: true,
      plugins: { legend: { display: true } },
      scales: {
        y: { beginAtZero: false, title: { display: true, text: 'Temperatura (°C)' } },
        x: { title: { display: true, text: 'Data / Horário' } }
      }
    }
  });
}

// ------------------------------------------------------------
//  atualizarSetpointAtual() — atualiza card e modal
// ------------------------------------------------------------
function atualizarSetpointAtual(dados) {
  if (!dados || dados.length === 0) return;
  const ultimo = [...dados].sort((a, b) =>
    new Date(b.timestamp) - new Date(a.timestamp))[0];
  const p = typeof ultimo.payload === 'string'
    ? JSON.parse(ultimo.payload) : ultimo.payload;
  const sp = p.setpoint;
  if (sp != null && sp !== -99) {
    const valor = parseFloat(sp).toFixed(1);
    const elCard  = document.getElementById('setpoint-atual');
    const elModal = document.getElementById('modal-sp-atual');
    if (elCard)  elCard.textContent  = valor;
    if (elModal) elModal.textContent = valor;
  }
}

function atualizarHoraUltimaAtualizacao() {
  const el = document.getElementById('ultima-atualizacao');
  if (el) {
    el.textContent = 'Última atualização: ' +
      new Date().toLocaleTimeString('pt-BR', {
        hour: '2-digit', minute: '2-digit', second: '2-digit'
      });
  }
}

function iniciarAutoRefresh() {
  if (intervaloAtualizacao) clearInterval(intervaloAtualizacao);
  intervaloAtualizacao = setInterval(() => { carregarDados(); }, 60000);
}

function pararAutoRefresh() {
  if (intervaloAtualizacao) { clearInterval(intervaloAtualizacao); intervaloAtualizacao = null; }
}

function preencherDatasPadrao() {
  const agora = new Date();
  const ontem = new Date(agora.getTime() - 24 * 60 * 60 * 1000);
  const fmt     = d => d.toISOString().split('T')[0];
  const fmtHora = d => d.toTimeString().slice(0, 5);
  document.getElementById('data-inicio').value = fmt(ontem);
  document.getElementById('hora-inicio').value = fmtHora(ontem);
  document.getElementById('data-fim').value    = fmt(agora);
  document.getElementById('hora-fim').value    = fmtHora(agora);

  ['data-inicio', 'hora-inicio', 'data-fim', 'hora-fim'].forEach(id => {
    document.getElementById(id).addEventListener('change', atualizarGraficoPorPeriodo);
  });
}

// ------------------------------------------------------------
//  Modal Setpoint
// ------------------------------------------------------------
function abrirModalSetpoint() {
  const sp = document.getElementById('setpoint-atual').textContent;
  document.getElementById('modal-sp-atual').textContent = sp;
  document.getElementById('setpoint-novo').value = '';
  document.getElementById('setpoint-feedback').textContent = '';
  document.getElementById('setpoint-feedback').className = 'setpoint-feedback';
  document.getElementById('modal-setpoint').classList.add('aberto');
  setTimeout(() => document.getElementById('setpoint-novo').focus(), 100);
}

function fecharModalSetpoint(event) {
  if (event && event.target !== document.getElementById('modal-setpoint')) return;
  document.getElementById('modal-setpoint').classList.remove('aberto');
}

// ------------------------------------------------------------
//  enviarSetpoint()
// ------------------------------------------------------------
async function enviarSetpoint() {
  const input    = document.getElementById('setpoint-novo');
  const feedback = document.getElementById('setpoint-feedback');
  const valor    = parseFloat(input.value);

  feedback.textContent = '';
  feedback.className   = 'setpoint-feedback';

  if (isNaN(valor) || valor < 15 || valor > 60) {
    feedback.textContent = 'Valor inválido. Use entre 15 e 60°C.';
    feedback.classList.add('erro');
    return;
  }

  const token = await getIdToken();
  if (!token) {
    feedback.textContent = 'Sessão expirada. Faça login novamente.';
    feedback.classList.add('erro');
    return;
  }

  feedback.textContent = 'Enviando...';
  feedback.classList.add('aguardando');

  try {
    const response = await fetch(CONFIG.api.comandos, {
      method: 'POST',
      headers: { 'Authorization': token, 'Content-Type': 'application/json' },
      body: JSON.stringify({ comando: 'setpoint', valor: valor })
    });

    if (response.ok) {
      feedback.textContent = `Setpoint ${valor.toFixed(1)}°C enviado! Aguarde o próximo ciclo.`;
      feedback.className = 'setpoint-feedback sucesso';
      input.value = '';
      // Fecha modal após 2 segundos
      setTimeout(() => fecharModalSetpoint(), 2000);
    } else {
      const err = await response.json().catch(() => ({}));
      feedback.textContent = 'Erro: ' + (err.erro || response.status);
      feedback.className = 'setpoint-feedback erro';
    }
  } catch (err) {
    feedback.textContent = 'Erro de conexão. Tente novamente.';
    feedback.className = 'setpoint-feedback erro';
    console.error(err);
  }
}

// ------------------------------------------------------------
//  exportarPDF()
// ------------------------------------------------------------
async function exportarPDF() {
  const { jsPDF } = window.jspdf;
  const dataInicio = document.getElementById('data-inicio').value;
  const horaInicio = document.getElementById('hora-inicio').value;
  const dataFim    = document.getElementById('data-fim').value;
  const horaFim    = document.getElementById('hora-fim').value;

  if (!dataInicio || !horaInicio || !dataFim || !horaFim) {
    alert('Por favor, preencha a data e hora de início e fim.'); return;
  }

  const inicio = new Date(`${dataInicio}T${horaInicio}:00`);
  const fim    = new Date(`${dataFim}T${horaFim}:59`);

  if (inicio >= fim) {
    alert('A data/hora de início deve ser anterior à data/hora de fim.'); return;
  }

  const dadosPeriodo = await carregarDados(inicio, fim);
  if (!dadosPeriodo || dadosPeriodo.length === 0) {
    alert('Nenhum dado encontrado para o período selecionado.'); return;
  }

  renderizarGrafico(dadosPeriodo);
  await new Promise(resolve => setTimeout(resolve, 400));

  const doc = new jsPDF();
  const fmtBR = d => d.toLocaleString('pt-BR', {
    day: '2-digit', month: '2-digit', year: 'numeric',
    hour: '2-digit', minute: '2-digit'
  });

  doc.setFontSize(18); doc.setTextColor(45, 106, 79);
  doc.text('FarmaIoT - Relatório de Temperatura', 14, 20);
  doc.setFontSize(11); doc.setTextColor(60, 60, 60);
  doc.text('Dispositivo: farmaiot-esp32', 14, 32);
  doc.text('Gerado em: ' + new Date().toLocaleString('pt-BR'), 14, 39);
  doc.text('Período: ' + fmtBR(inicio) + '  até  ' + fmtBR(fim), 14, 46);
  doc.text('Total de registros: ' + dadosPeriodo.length, 14, 53);
  doc.text('Temperatura Atual:  ' + document.getElementById('temp-atual').textContent, 14, 64);
  doc.text('Temperatura Mínima: ' + document.getElementById('temp-min').textContent,   14, 71);
  doc.text('Temperatura Máxima: ' + document.getElementById('temp-max').textContent,   14, 78);

  const imgData = document.getElementById('grafico').toDataURL('image/png');
  doc.addImage(imgData, 'PNG', 14, 86, 182, 85);

  doc.addPage();
  doc.setFontSize(13); doc.setTextColor(45, 106, 79);
  doc.text('Registros do Período', 14, 18);

  const colData = 14, colTemp = 95, colSP = 140, colStatus = 168;
  let y = 30;

  const desenharCabecalho = () => {
    doc.setFontSize(10); doc.setTextColor(255,255,255);
    doc.setFillColor(45,106,79); doc.rect(14, y-6, 182, 9, 'F');
    doc.text('Data / Horário',   colData,   y);
    doc.text('Temperatura (°C)', colTemp,   y);
    doc.text('Setpoint (°C)',    colSP,     y);
    doc.text('Status',           colStatus, y);
    doc.setTextColor(40,40,40);
  };
  desenharCabecalho();

  const ordenados = [...dadosPeriodo].sort((a,b) =>
    new Date(a.timestamp) - new Date(b.timestamp));

  let alt = false;
  for (const d of ordenados) {
    y += 9;
    if (y > 280) { doc.addPage(); y = 20; desenharCabecalho(); y += 9; }
    const p = typeof d.payload === 'string' ? JSON.parse(d.payload) : d.payload;
    const dataFmt = new Date(d.timestamp).toLocaleString('pt-BR', {
      day:'2-digit', month:'2-digit', year:'numeric',
      hour:'2-digit', minute:'2-digit', second:'2-digit'
    });
    const temp   = parseFloat(p.temperatura).toFixed(1);
    const sp     = p.setpoint != null ? parseFloat(p.setpoint).toFixed(1) : '--';
    const status = p.status || 'ok';
    if (alt) { doc.setFillColor(240,248,244); doc.rect(14,y-6,182,9,'F'); }
    alt = !alt;
    doc.setFontSize(9);
    doc.text(dataFmt, colData, y);
    doc.text(temp,    colTemp, y);
    doc.text(sp,      colSP,   y);
    doc.text(status,  colStatus, y);
  }

  doc.save(`farmaiot-${dataInicio}_${horaInicio.replace(':','-')}-ate-${dataFim}_${horaFim.replace(':','-')}.pdf`);
  carregarDados();
}
