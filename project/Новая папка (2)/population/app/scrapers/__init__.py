from app.scrapers.base import BaseScraper
from app.scrapers.restcountries import RestCountriesScraper
from app.scrapers.statisticstimes import StatisticsTimesScraper
from app.scrapers.wikipedia import WikipediaScraper


def get_scraper(source: str) -> BaseScraper:
    scrapers = {
        "wikipedia": WikipediaScraper,
        "statisticstimes": StatisticsTimesScraper,
        "restcountries": RestCountriesScraper,
    }
    if source not in scrapers:
        raise ValueError(f"Unknown data source: {source!r}. Choose from: {list(scrapers)}")
    return scrapers[source]()
