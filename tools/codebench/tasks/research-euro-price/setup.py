import datetime, json, urllib.parse
from bench_lib import http_get


def ptax(moeda):
    """ultima cotacao de fechamento PTAX (compra, venda) da moeda nos ultimos 15 dias"""
    fim = datetime.date.today(); ini = fim - datetime.timedelta(days=15)
    u = ("https://olinda.bcb.gov.br/olinda/servico/PTAX/versao/v1/odata/CotacaoMoedaPeriodo(moeda=@moeda,dataInicial=@dataInicial,"
         "dataFinalCotacao=@dataFinalCotacao)?@moeda='%s'&@dataInicial='%s'&@dataFinalCotacao='%s'&$format=json&$top=1000"
         % (moeda, ini.strftime("%m-%d-%Y"), fim.strftime("%m-%d-%Y")))
    v = [x for x in json.loads(http_get(u))["value"] if x["tipoBoletim"] == "Fechamento"]
    if not v:
        raise RuntimeError("PTAX sem fechamento")
    return float(v[-1]["cotacaoVenda"])


def setup(work):
    e = ptax("EUR")
    return dict(vars={"eur": e, "ref": "1: %.4f\n2: %.2f" % (e, 1250 * e)})
